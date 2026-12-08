/* gk boot3 - the player's own game patches in the PS Patch System's XML format, applied while GTA VI is stopped at
 * startup, after this payload's own patches. No PS Patch System needed. Included by boot3/main.c (GK_GAME_PATCHES)
 * after the built-in fix groups; uses its g_log, write_code, BASE and fix tables.
 *
 * Adapted from Swordpdf/ps5-mvfg native/one/user_patches.inc (GPL-3.0): same file locations idea, same XML parser,
 * the same "whole entry or nothing" rule and the same per-entry undo.
 *
 * Safety. An XML line carries no original bytes, so nothing here can tell a wrong address from a right one:
 *   - only entries for 01.002.001 / eboot.bin, and only after boot3 itself verified the game's code (try_patch checks
 *     context hashes of every FPS site, the heap immediates and the pool constants: a different build never gets here);
 *   - every line is checked before anything is written: inside the eboot, readable, not on one of this payload's own
 *     sites (third-buffer cave and hook, 120 Hz wrapper, flip and pad hooks, Mihawk/LSFG blob and state, pool sizes,
 *     FPS and render-scale sites, built-in patches applied at this launch), not on another of the player's entries;
 *   - entries that set frame rate or render scale are refused (this payload owns those) unless
 *     /data/lpz/switches/allow-res-patches exists;
 *   - an entry is written whole or not at all; a failed write puts back every byte the entry changed;
 *   - every changed line is logged in boot3.txt with the bytes it replaced. */
#pragma once
#include <dirent.h>
#include <fcntl.h>
#include <strings.h>
#include "../shared/xml_patches.h"
#include "../shared/gk_patches_cfg.h"
#include "../mihawk/state.h"

#define UP_EBOOT_END   (BASE + 0xe7c8000UL)   /* GTA VI 01.002.001: eboot text + data */
#define UP_MAX_FILES   16
#define UP_MAX_BYTES   (1u << 20)
#define UP_MAX         64
#define UP_MAX_RANGES  512
#define UP_ALLOW_RES   GK_XML_SWDIR "/allow-res-patches"

enum { UP_NA, UP_OFF, UP_WANT, UP_APPLIED, UP_ALREADY, UP_SKIPPED };
static const char *const UP_STATE_NAME[] = {"na", "off", "on", "applied", "already", "skipped"};
struct up_ent { struct xp_entry e; int file, state; char why[XP_WHY_MAX + 48]; };
static struct { char name[96]; char *buf; size_t len; } up_files[UP_MAX_FILES];
static int up_nfiles, up_n, up_want;
static struct up_ent up_ents[UP_MAX];

/* ---- this payload's own sites (absolute VA): an XML line may not change them ---- */
#define UP_NKEEP_MAX 96
static struct { uint64_t va; uint32_t len; const char *what; } up_keep[UP_NKEEP_MAX];
static int up_nkeep;
static void up_keep_add(uint64_t va, uint32_t len, const char *what) {
  if (up_nkeep < UP_NKEEP_MAX) { up_keep[up_nkeep].va = va; up_keep[up_nkeep].len = len; up_keep[up_nkeep].what = what; up_nkeep++; }
}
static void up_keep_fix(const struct fix_site *s, int n, const char *what) {
  for (int i = 0; i < n; i++) up_keep_add(BASE + s[i].rva, s[i].len, what);
}
/* the built-in groups switched on at this launch are kept too; a switched-off one is the player's to replace */
static void up_keep_build(const struct gk_patch_cfg *cfg) {
  up_nkeep = 0;
  up_keep_add(CAVE_HOOK, 5, "the third-buffer hook");
  up_keep_add(CAVE_ADDR, sizeof CAVE_CODE, "the third-buffer routine");
  up_keep_add(CAVE_STATE, 0x80, "the third-buffer record");
  for (int i = 0; i < 10; i++) up_keep_add(BASE + POOL_RVAS[i], 8, "the memory pool size");
  for (size_t i = 0; i < FPS_SITES; i++) up_keep_add(BASE + g_fps_sites[i].rva, g_fps_sites[i].len, "the FPS / 120 Hz timing");
#ifndef LPZ_NO_120
  up_keep_add(BASE + FORCE120_CAVE_RVA, sizeof force120_template, "the 120 Hz wrapper");
  up_keep_add(BASE + FORCE120_SYM_RVA, sizeof(struct force120_syms), "the 120 Hz wrapper");
  up_keep_add(BASE + FORCE120_GOT_RVA, 8, "the 120 Hz wrapper (sceVideoOutOpen)");
  up_keep_add(BASE + FORCE120_STATUS_RVA, 4, "the 120 Hz status");
#endif
  up_keep_add(BASE + 0xe7bbb08u, 1, "the frame lock");
  up_keep_add(BASE + 0xabab49cu, 8, "the live frame timer");
  up_keep_add(BASE + 0xe3be220u, 4, "the live frame target");
  up_keep_add(BASE + 0x852213bu, 5, "the frame generation flip hook");
  up_keep_add(BASE + 0xa3eb6c0u, 8, "the flip function pointer");
  up_keep_add(MH_PAD_GOT, 8, "the menu's controller hook");
  up_keep_add(MH_UNREG_GOT, 8, "the display close hook");
  up_keep_add(MH_BLOB_ADDR, (uint32_t)MH_BLOB_MAX, "frame generation's code");
  up_keep_add(MH_STATE_ADDR, 0xF00, "frame generation's shared state");
  up_keep_add(BASE + g_res_fix.rva, g_res_fix.len, "the render scale");
  up_keep_fix(CLOSE_FIX, 1, "the built-in close fix");
  if (cfg->weather_fix) up_keep_fix(WEATHER_FIX, 7, "the built-in weather fix (switch it off to use this)");
  if (cfg->motion_blur_off) up_keep_fix(MB_FIX, 2, "the built-in motion blur off");
  if (cfg->perf_graphics) {
    up_keep_fix(GFX_FIX, 3, "the built-in performance graphics");
    up_keep_fix(LOW_REFL_MAP, 1, "the built-in performance graphics");
    up_keep_fix(LOW_BVH, 1, "the built-in performance graphics");
  }
}
static int up_overlap(uint64_t a, uint32_t alen, uint64_t b, uint32_t blen) { return a < b + blen && b < a + alen; }

/* frame-rate / output-size / render-share sites other XML packs write (absolute VA, from ps5-mvfg's list) */
static const uint32_t UP_RES_SITES[] = {
  0x04373db4u, 0x04373dc9u, 0x04373dd7u, 0x04373e51u, 0x04373e57u, 0x04373ecdu, 0x04373ef3u,
  0x044d2bc8u, 0x044d2be1u, 0x045ec831u, 0x0afab49cu, 0x0afab4a0u,
  0x048a3300u, 0x0891c8a8u, 0x08922321u, 0x066eadc0u, 0x066e6bc5u,
};
static int up_res_entry(const char *b, const struct xp_entry *e) {
  struct stat st; static struct xp_line l; char why[XP_WHY_MAX]; size_t pos = e->body;
  if (stat(UP_ALLOW_RES, &st) == 0) return 0;
  while (xp_entry_line(e, b, &pos, &l, why, sizeof why) == XP_LINE_OK)
    for (size_t i = 0; i < sizeof UP_RES_SITES / sizeof UP_RES_SITES[0]; i++)
      if (up_overlap(l.addr, l.len, UP_RES_SITES[i], 1)) return 1;
  return 0;
}

/* ---- loading (before the game starts: no frozen game waits on the file system) ---- */
static void up_load_file(const char *path, const char *shown) {
  if (up_nfiles >= UP_MAX_FILES) { fprintf(g_log, "xml: more than %d files, %s not read\n", UP_MAX_FILES, shown); return; }
  int fd = open(path, O_RDONLY);
  if (fd < 0) return;
  off_t size = lseek(fd, 0, SEEK_END);
  if (size <= 0 || (uint64_t)size > UP_MAX_BYTES || lseek(fd, 0, SEEK_SET) != 0) {
    fprintf(g_log, "xml: %s is %s - not read\n", shown, size <= 0 ? "empty" : "over 1 MiB"); close(fd); return;
  }
  char *b = malloc((size_t)size + 1); size_t got = 0;
  while (b && got < (size_t)size) { ssize_t r = read(fd, b + got, (size_t)size - got); if (r <= 0) break; got += (size_t)r; }
  close(fd);
  if (!b || got != (size_t)size) { fprintf(g_log, "xml: could not read %s\n", shown); free(b); return; }
  b[got] = 0;
  if (xp_title_ok(b, got, GTA6_TITLE_ID) == 0) {
    fprintf(g_log, "xml: %s has no " GTA6_TITLE_ID " in its TitleID list - skipped\n", shown); free(b); return;
  }
  int f = up_nfiles++;
  snprintf(up_files[f].name, sizeof up_files[f].name, "%s", shown);
  up_files[f].buf = b; up_files[f].len = got;
  size_t pos = 0; int listed = 0, dup = 0; struct up_ent *u;
  while (up_n < UP_MAX && (u = &up_ents[up_n], xp_next_entry(b, got, &pos, &u->e))) {
    int seen = 0;
    for (int k = 0; k < up_n && !seen; k++) seen = up_ents[k].e.id == u->e.id;
    if (seen) { dup++; continue; }
    u->file = f; u->state = UP_NA;
    const struct xp_entry *e = &u->e; char why[sizeof u->why] = "";
    if (e->bad || e->unsupported) snprintf(why, sizeof why, "%s%s", e->unsupported ? "not supported: " : "", e->why);
    else if (!e->nlines) snprintf(why, sizeof why, "it has no lines");
    else if (e->appver[0] && strcmp(e->appver, GK_XML_APPVER)) snprintf(why, sizeof why, "made for %s (needs " GK_XML_APPVER ")", e->appver);
    else if (e->appelf[0] && strcasecmp(e->appelf, "eboot.bin")) snprintf(why, sizeof why, "patches %s, not eboot.bin", e->appelf);
    else if (up_res_entry(b, e)) snprintf(why, sizeof why, "sets FPS/resolution (this mod owns them)");
    else {
      char flag[64]; struct stat st;
      snprintf(flag, sizeof flag, GK_XML_FLAG "%08x", e->id);
      u->state = stat(flag, &st) == 0 ? UP_WANT : UP_OFF;
      up_want += u->state == UP_WANT;
    }
    memcpy(u->why, why, sizeof why);
    up_n++; listed++;
  }
  fprintf(g_log, "xml: %s: %d entr%s%s%s\n", shown, listed, listed == 1 ? "y" : "ies",
          dup ? " (duplicates listed once)" : "", up_n >= UP_MAX ? " (list full)" : "");
}
static int up_cmp(const void *a, const void *b) { return strcmp((const char *)a, (const char *)b); }
static void up_load(void) {
  mkdir(GK_XML_DIR, 0777); mkdir(GK_XML_SWDIR, 0777);
  up_load_file(GK_XML_PSP, "xml_prospero/" GTA6_TITLE_ID ".xml");
  static char names[UP_MAX_FILES][64]; int nn = 0;
  DIR *d = opendir(GK_XML_DIR);
  if (d) {
    struct dirent *de;
    while ((de = readdir(d)) != NULL && nn < UP_MAX_FILES) {
      size_t l = strlen(de->d_name);
      if (l > 4 && l < sizeof names[0] && !strcasecmp(de->d_name + l - 4, ".xml")) memcpy(names[nn++], de->d_name, l + 1);
    }
    closedir(d);
  }
  qsort(names, (size_t)nn, sizeof names[0], up_cmp);
  for (int i = 0; i < nn; i++) {
    char p[160], shown[96];
    snprintf(p, sizeof p, GK_XML_DIR "/%s", names[i]);
    snprintf(shown, sizeof shown, "patches/%s", names[i]);
    up_load_file(p, shown);
  }
  fprintf(g_log, "xml: %d entr%s in %d file(s), %d switched on\n", up_n, up_n == 1 ? "y" : "ies", up_nfiles, up_want);
}

static void up_hex(char *s, size_t cap, const uint8_t *b, uint32_t n) {
  s[0] = 0;
  for (uint32_t i = 0; i < n && i < 8 && 2 * i + 3 <= cap; i++) snprintf(s + 2 * i, cap - 2 * i, "%02x", b[i]);
  if (n > 8 && strlen(s) + 3 <= cap) strcat(s, "..");
}
static int up_write(pid_t pid, uint64_t at, const uint8_t *src, uint32_t n) {
  static uint8_t back[XP_LINE_MAX];
  if (n > sizeof back || write_code(pid, (intptr_t)at, src, n)) return -1;
  return kernel_proc_copyout(pid, (intptr_t)at, back, n) == 0 && memcmp(back, src, n) == 0 ? 0 : -1;
}

#define UP_UNDO_BYTES (64u * 1024u)
#define UP_UNDO_LINES 256u
static uint8_t up_undo_bytes[UP_UNDO_BYTES];
static struct { uint64_t va; uint32_t len, off; } up_undo[UP_UNDO_LINES];

/* ---- applying (game stopped, after the built-in patches) ---- */
static void up_apply(pid_t pid, const struct gk_patch_cfg *cfg) {
  if (!up_want) return;
  up_keep_build(cfg);
  static struct xp_line l;
  static uint8_t cur[XP_LINE_MAX];
  static struct { uint64_t va; uint32_t len; int ent; } done[UP_MAX_RANGES];
  int ndone = 0, applied = 0;
  for (int k = 0; k < up_n; k++) {
    struct up_ent *u = &up_ents[k];
    if (u->state != UP_WANT) continue;
    const char *b = up_files[u->file].buf;
    /* pass 1: every line checked, nothing written */
    size_t pos = u->e.body; int line = 0, noop = 0; uint32_t undo_need = 0;
    char lwhy[XP_WHY_MAX] = "";
    u->why[0] = 0;
    for (int r; !u->why[0] && (r = xp_entry_line(&u->e, b, &pos, &l, lwhy, sizeof lwhy)) != XP_LINE_NONE; line++) {
      if (r != XP_LINE_OK) { snprintf(u->why, sizeof u->why, "line %d: %s", line + 1, lwhy); break; }
      if (l.addr < BASE || (uint64_t)l.addr + l.len > UP_EBOOT_END) {
        snprintf(u->why, sizeof u->why, "line %d: %#x is outside the eboot", line + 1, l.addr); break;
      }
      if (kernel_proc_copyout(pid, l.addr, cur, l.len)) {
        snprintf(u->why, sizeof u->why, "line %d: %#x cannot be read", line + 1, l.addr); break;
      }
      if (!memcmp(cur, l.bytes, l.len)) { noop++; continue; }   /* already these bytes: changes nothing */
      undo_need += l.len;
      if (undo_need > UP_UNDO_BYTES || line - noop >= (int)UP_UNDO_LINES) {
        snprintf(u->why, sizeof u->why, "too large to undo safely"); break;
      }
      for (int s = 0; s < up_nkeep && !u->why[0]; s++)
        if (up_overlap(l.addr, l.len, up_keep[s].va, up_keep[s].len))
          snprintf(u->why, sizeof u->why, "line %d (%#x) would change %s", line + 1, l.addr, up_keep[s].what);
      for (int i = 0; i < ndone && !u->why[0]; i++)
        if (up_overlap(l.addr, l.len, done[i].va, done[i].len)) {
          char w[sizeof u->why];
          snprintf(w, sizeof w, "line %d (%#x) overlaps \"%s\"", line + 1, l.addr, up_ents[done[i].ent].e.name);
          memcpy(u->why, w, sizeof w);
        }
    }
    if (u->why[0]) { u->state = UP_SKIPPED; fprintf(g_log, "xml \"%s\": SKIPPED - %s\n", u->e.name, u->why); continue; }
    if (noop == line) { u->state = UP_ALREADY; fprintf(g_log, "xml \"%s\": already in place\n", u->e.name); continue; }
    /* pass 2: the writes, each read back; the old bytes are kept first so a failure puts everything back */
    pos = u->e.body;
    int n = 0, failed = 0; uint32_t nundo = 0, undo_off = 0;
    fprintf(g_log, "xml \"%s\" (%s, %d line%s):\n", u->e.name, up_files[u->file].name, line, line == 1 ? "" : "s");
    while (!failed && xp_entry_line(&u->e, b, &pos, &l, lwhy, sizeof lwhy) == XP_LINE_OK) {
      char was[24], now[24];
      n++;
      if (kernel_proc_copyout(pid, l.addr, cur, l.len)) { failed = n; break; }
      if (!memcmp(cur, l.bytes, l.len)) continue;
      if (nundo >= UP_UNDO_LINES || undo_off + l.len > UP_UNDO_BYTES) { failed = n; break; }
      memcpy(up_undo_bytes + undo_off, cur, l.len);
      up_undo[nundo].va = l.addr; up_undo[nundo].len = l.len; up_undo[nundo].off = undo_off;
      nundo++; undo_off += l.len;
      up_hex(was, sizeof was, cur, l.len); up_hex(now, sizeof now, l.bytes, l.len);
      int ok = up_write(pid, l.addr, l.bytes, l.len) == 0;
      fprintf(g_log, "  %#010x +%u: %s -> %s%s\n", l.addr, l.len, was, now, ok ? "" : "  WRITE FAILED");
      if (!ok) failed = n;
    }
    if (failed) {
      int back_ok = 1;
      for (uint32_t i = nundo; i-- > 0;)
        back_ok &= up_write(pid, up_undo[i].va, up_undo_bytes + up_undo[i].off, up_undo[i].len) == 0;
      u->state = UP_SKIPPED;
      snprintf(u->why, sizeof u->why, back_ok ? "line %d could not be written; undone" : "line %d failed and undo FAILED", failed);
      fprintf(g_log, "  -> %s\n", u->why);
      continue;
    }
    for (uint32_t i = 0; i < nundo && ndone < UP_MAX_RANGES; i++) {
      done[ndone].va = up_undo[i].va; done[ndone].len = up_undo[i].len; done[ndone].ent = k; ndone++;
    }
    u->state = UP_APPLIED; applied++;
    fprintf(g_log, "  -> applied\n");
  }
  fprintf(g_log, "xml: %d applied\n", applied);
}
/* entries still "on" when boot3 never got to apply them (patch refused, game gone): say so in the list */
static void up_mark_unapplied(const char *why) {
  for (int k = 0; k < up_n; k++)
    if (up_ents[k].state == UP_WANT) { up_ents[k].state = UP_SKIPPED; snprintf(up_ents[k].why, sizeof up_ents[k].why, "%s", why); }
}

/* the list the menu reads: "id<TAB>state<TAB>file<TAB>name<TAB>note<TAB>detail", ASCII, one entry a line */
static void up_clean(char *d, size_t cap, const char *s) {
  size_t o = 0;
  for (; *s && o + 1 < cap; s++) {
    unsigned char c = (unsigned char)*s;
    if ((c & 0xc0) == 0x80) continue;
    d[o++] = c < 0x20 || c == '\t' ? ' ' : c >= 0x7f ? '?' : (char)c;
  }
  d[o] = 0;
}
static void up_write_list(void) {
  FILE *o = fopen(GK_XML_LIST ".tmp", "w");
  if (!o) return;
  fprintf(o, "# XML patches found at the last game launch (written by boot3, read by the in-game menu)\n");
  for (int k = 0; k < up_n; k++) {
    const struct up_ent *u = &up_ents[k];
    char name[XP_NAME_MAX], note[XP_NOTE_MAX], why[sizeof u->why];
    up_clean(name, sizeof name, u->e.name); up_clean(note, sizeof note, u->e.note); up_clean(why, sizeof why, u->why);
    fprintf(o, "%08x\t%s\t%s\t%s\t%s\t%s\n", u->e.id, UP_STATE_NAME[u->state], up_files[u->file].name, name, note, why);
  }
  fclose(o);
  rename(GK_XML_LIST ".tmp", GK_XML_LIST);
}
