/* gk game patches - shared by boot3 (applies them while GTA VI starts) and the in-game menu (switches them).
 *
 *   /data/lpz/gk-patches.txt         built-in patch switches, key=0|1, and target_fps=30|40|50 (missing file or key =
 *                                    the v0.9 default)
 *   /data/lpz/patches/<name>.xml     the player's own patches, PS Patch System XML format
 *   /data/user/patches/xml_prospero/PPSA38500.xml   the PS Patch System's own file (read too, never changed)
 *   /data/lpz/switches/xml-<id>      an empty file: that XML entry is switched on (the menu creates/removes it)
 *   /data/lpz/xml-list.txt           written by boot3 at every launch: what it found and what it did (the menu reads it)
 *
 * Every switch applies at the next game launch: boot3 writes patches only while the game is stopped at startup. */
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define GK_PATCH_CFG   "/data/lpz/gk-patches.txt"
#define GK_XML_DIR     "/data/lpz/patches"
#define GK_XML_PSP     "/data/user/patches/xml_prospero/PPSA38500.xml"
#define GK_XML_SWDIR   "/data/lpz/switches"
#define GK_XML_FLAG    GK_XML_SWDIR "/xml-"   /* + %08x id */
#define GK_XML_LIST    "/data/lpz/xml-list.txt"
#define GK_XML_APPVER  "01.002.001"

struct gk_patch_cfg {
  int motion_blur_off;   /* MB_FIX           (v0.9: on) */
  int weather_fix;       /* WEATHER_FIX      (v0.9: on) */
  int perf_graphics;     /* GFX_FIX + low reflections map + low BVH (v0.9: on; frees GPU time for LSFG) */
  int xml;               /* apply the switched-on XML entries at all (master switch) */
  int target_fps;        /* game frame-time target: 30, 40 (v0.9) or 50. The menu's FPS lock holds the game at it. */
};
static const struct gk_patch_cfg GK_PATCH_DEFAULTS = {1, 1, 1, 1, 40};
static int gk_target_ok(int v) { return v == 30 || v == 40 || v == 50; }

static const struct { const char *key; size_t off; } GK_PATCH_KEYS[] = {
  {"motion_blur_off", __builtin_offsetof(struct gk_patch_cfg, motion_blur_off)},
  {"weather_fix",     __builtin_offsetof(struct gk_patch_cfg, weather_fix)},
  {"perf_graphics",   __builtin_offsetof(struct gk_patch_cfg, perf_graphics)},
  {"xml_patches",     __builtin_offsetof(struct gk_patch_cfg, xml)},
};
#define GK_NPATCH_KEYS ((int)(sizeof GK_PATCH_KEYS / sizeof GK_PATCH_KEYS[0]))

static void gk_patch_cfg_load(struct gk_patch_cfg *c) {
  *c = GK_PATCH_DEFAULTS;
  FILE *f = fopen(GK_PATCH_CFG, "r");
  if (!f) return;
  char l[96];
  while (fgets(l, sizeof l, f)) {
    for (int i = 0; i < GK_NPATCH_KEYS; i++) {
      size_t n = strlen(GK_PATCH_KEYS[i].key);
      if (!strncmp(l, GK_PATCH_KEYS[i].key, n) && l[n] == '=')
        *(int *)((char *)c + GK_PATCH_KEYS[i].off) = atoi(l + n + 1) != 0;
    }
    if (!strncmp(l, "target_fps=", 11) && gk_target_ok(atoi(l + 11))) c->target_fps = atoi(l + 11);
  }
  fclose(f);
}
__attribute__((unused)) static int gk_patch_cfg_save(const struct gk_patch_cfg *c) {
  FILE *f = fopen(GK_PATCH_CFG ".tmp", "w");
  if (!f) return 0;
  for (int i = 0; i < GK_NPATCH_KEYS; i++)
    fprintf(f, "%s=%d\n", GK_PATCH_KEYS[i].key, *(const int *)((const char *)c + GK_PATCH_KEYS[i].off));
  fprintf(f, "target_fps=%d\n", gk_target_ok(c->target_fps) ? c->target_fps : 40);
  fflush(f); fsync(fileno(f));             /* on disk before a cold reboot */
  fclose(f);
  return rename(GK_PATCH_CFG ".tmp", GK_PATCH_CFG) == 0;
}
