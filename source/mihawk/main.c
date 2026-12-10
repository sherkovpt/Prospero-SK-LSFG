/* Menoli mihawk - injetor do MihawkGen no GTA VI.
 * MODE=1 (foto): roda a rede uma vez e salva em /data/lpz/mh/ as entradas (960x540), o quadro
 *                gerado (1920x1080) e o fluxo/mascara do ultimo bloco, para comparar com o PC.
 * MODE=2 (ao vivo): frame gen na tela por DUR segundos.
 * Log: /data/lpz/mihawk.txt */
#include <sys/types.h>
#include <sys/sysctl.h>
#include <sys/user.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <unistd.h>
#include <time.h>
#include <ps5/kernel.h>
#ifdef GK_EXIT_GUARD
#define GK_EXIT_GUARD_SUSPEND
#include "../shared/game_exit_guard.h"
#define kernel_proc_copyin game_exit_guard_copyin
#define kernel_proc_copyout game_exit_guard_copyout
#endif
#include "../shared/app_info.h"
#include "state.h"
#ifdef GK_DRS40
#include "../shared/drs40.h"
#if !defined(GK_HDR_AUTO) || !defined(GK_FOCUS_PAUSE) || !defined(LPZ_TIMING_ONLY)
#error GK_DRS40 requires the headless 120 Hz focus profile
#endif
#endif
#include "pipe.h"
#include "blob_bin.h"
#include "blob_off.h"
#include "font_bin.h"
#ifdef GK_FOCUS_PAUSE
#include "focus_log.h"
int sceLncUtilGetAppIdOfRunningBigApp(void);
struct focus_watch { char *buf; size_t cap; uint32_t appid, last_focus; int paused;
#ifdef GK_FOCUS_KEEP_LAST
  int history_rotated;
#endif
};
static int focus_watch_read(struct focus_watch *w, uint32_t *focus) {
  size_t n = w->cap;
  if (sysctlbyname("kern.msgbuf", w->buf, &n, NULL, 0) || n > w->cap) return -1;
  return focus_last_controller(w->buf, n, focus) ? 1 : 0;
}
static int focus_watch_init(struct focus_watch *w, FILE *f) {
  memset(w, 0, sizeof *w);
  int id = sceLncUtilGetAppIdOfRunningBigApp();
  size_t n = 0;
  if (id <= 0 || id == -1 || sysctlbyname("kern.msgbuf", NULL, &n, NULL, 0) ||
      n < 1024 || n > 1024 * 1024) {
    fprintf(f, "focus preflight unavailable: game appid=%#x msgbuf=%zu\n", id, n);
    return 0;
  }
  w->appid = (uint32_t)id;
  w->cap = n;
  w->buf = malloc(n);
  uint32_t focus = 0;
  int rc = w->buf ? focus_watch_read(w, &focus) : -1;
  fprintf(f, "focus preflight: game appid=%#x focus=%#x msgbuf=%zu read=%d\n",
          w->appid, focus, n, rc);
  if (rc != 1 || focus != w->appid) { free(w->buf); w->buf = NULL; return 0; }
  w->last_focus = focus;
  return 1;
}
static void focus_watch_tick(struct focus_watch *w, pid_t pid, FILE *f) {
  uint32_t focus = 0;
  int rc = focus_watch_read(w, &focus);
#ifdef GK_FOCUS_KEEP_LAST
  /* kern.msgbuf is a bounded ring. A busy game can evict its previous focus
   * line without any change of focus. Retain the last confirmed state until
   * a new positive focus event arrives; only a failed sysctl forces pause. */
  if (rc == 0) {
    if (!w->history_rotated) {
      fprintf(f, "focus history rotated: keeping last confirmed focus=%#x pause=%d\n",
              w->last_focus, w->paused);
      fflush(f); fsync(fileno(f));
      w->history_rotated = 1;
    }
    return;
  }
  if (rc == 1) w->history_rotated = 0;
#endif
  int pause = rc != 1 || focus != w->appid;
  if (pause != w->paused) {
    uint32_t value = (uint32_t)pause;
    int wr = kernel_proc_copyin(pid, &value,
        MH_STATE_ADDR + __builtin_offsetof(struct mh_state, focus_pause), sizeof value);
    fprintf(f, "focus transition: game=%#x focus=%#x read=%d pause=%d write=%d\n",
            w->appid, focus, rc, pause, wr);
    fflush(f); fsync(fileno(f));
    if (!wr) w->paused = pause;
  }
#ifdef GK_FOCUS_KEEP_LAST
  if (rc == 1) w->last_focus = focus;
#else
  w->last_focus = focus;
#endif
}
#endif
#if defined(GK_HDR_AUTO) && (!defined(LPZ_HEADLESS) || !defined(LPZ_NO_GUARD))
#error GK_HDR_AUTO requires the tested headless MihawkGen without Guard profile
#endif
#if defined(GK_LSFG_ONLY) && !defined(NO_LSFG)
#error GK_LSFG_ONLY requires the private-pack loader
#endif
#ifndef MODE
#define MODE 1
#endif
#define DUR 30
#ifndef NPASS_FOTO
#define NPASS_FOTO 99
#endif
_Static_assert(MP_OFF_STREAM == MH_OFF_STREAM, "stream");
extern const unsigned char WEIGHTS[];
extern const unsigned int WEIGHTS_LEN;

int sceKernelGetAppInfo(pid_t pid, app_info_t *info);
int sceNotificationSend(int userId, bool isLogged, const char *payload);
#include "../shared/brand.h"
static void notify(const char *msg) {
  char buf[1280], named[256];
  msg = brand_msg(msg, named, sizeof named);
  snprintf(buf, sizeof buf, "{\"rawData\":{\"viewTemplateType\":\"InteractiveToastTemplateB\",\"channelType\":\"Downloads\",\"useCaseId\":\"IDC\",\"toastOverwriteType\":\"No\",\"isImmediate\":true,\"priority\":100,\"viewData\":{%s\"message\":{\"body\":\"%s\"}},\"platformViews\":{}},\"createdDateTime\":\"2026-01-01T00:00:00.000Z\",\"expirationDuration\":0,\"queueType\":\"NotificationQueue\",\"viewTemplateType\":\"InteractiveToastTemplateB\",\"localNotificationId\":\"lpzfg\"}", brand_icon_json(), msg);
  sceNotificationSend(0xFE, true, buf);
}
#include "menu_logic.h"
static int g_cf_on = 1, g_cf_avail, g_cf_dirty;   /* dirty: switched in the menu, the lists are rebuilt with / without its passes */
static int g_bar_dirty;                          /* status bar switched in the menu: lists rebuilt with / without its passes */
/* sharpening (gk/gk_sharp.h): 0 off, 1 low, 2 medium, 3 high (UI buffer byte 5); dirty: switched between off and on in
 * the menu, the frame generation lists are rebuilt with / without its passes */
static int g_sharp, g_colour, g_sharp_dirty, g_sh_avail;   /* avail: the passes are in the pack (gk_sh_apply); colour shares them */
/* UI mask and camera cuts (gk/gk_post.h): the menu's switches; avail: bit 0 / 1 when their passes are in (and no switch file
 * turned them off) */
static int g_hud_on = 1, g_cuts_on = 1, g_po_avail;
#ifdef GK_POST
static void gk_po_live(pid_t pid);
static int gk_hud_live(void);
#else
static void gk_po_live(pid_t pid) { (void)pid; }
static int gk_hud_live(void) { return 0; }
#endif
static void gk_cf_push(pid_t pid);
static pid_t find_game(void) {
  int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0}; size_t sz = 0; pid_t found = -1;
  if (sysctl(mib, 4, NULL, &sz, NULL, 0)) return -1;
  void *buf = malloc(sz); if (!buf || sysctl(mib, 4, buf, &sz, NULL, 0)) return -1;
  for (char *p = buf; p < (char *)buf + sz;) { struct kinfo_proc *ki = (struct kinfo_proc *)p; p += ki->ki_structsize;
    app_info_t ai; memset(&ai, 0, sizeof ai);
    if (!sceKernelGetAppInfo(ki->ki_pid, &ai) && !strcmp(ki->ki_comm, "eboot.bin") && !strcmp(ai.title_id, GTA6_TITLE_ID)) { found = ki->ki_pid; break; } }
  free(buf); return found;
}
static intptr_t sym(pid_t pid, const char *lib, const char *name) {
  uint32_t h = 0; if (kernel_dynlib_handle(pid, lib, &h)) return 0; return kernel_dynlib_dlsym(pid, h, name);
}
#define BASE 0x400000
#ifndef LPZ_VERSION
#define LPZ_VERSION "dev"   /* build.sh passes the git version */
#endif
#define HOOK (BASE + 0x852213b)
static const uint8_t ORIG[5] = {0xe8, 0xd0, 0x70, 0xa4, 0x00};
static int write_code(pid_t pid, intptr_t addr, const void *buf, size_t len) {
  if (!kernel_proc_copyin(pid, buf, addr, len)) return 0;
  uint8_t probe;   /* process gone or address not mapped: do not touch its memory map */
  if (kernel_proc_copyout(pid, addr, &probe, 1)) return -1;
  intptr_t pg = addr & ~0x3fffL; size_t n = ((addr + len + 0x3fff) & ~0x3fffL) - pg;
  int old = kernel_get_vmem_protection(pid, pg, n);
  if (kernel_mprotect(pid, pg, n, PROT_READ | PROT_WRITE | PROT_EXEC)) return -1;
  int rc = kernel_proc_copyin(pid, buf, addr, len);
  kernel_mprotect(pid, pg, n, old);
  return rc;
}
#ifdef GK_MENU
#if !defined(LPZ_HEADLESS) || !defined(GK_LSFG_ONLY)
#error GK_MENU is the overlay menu of the headless LSFG-only profile
#endif
#include "gk_menu.h"
#endif

#if !defined(LPZ_HEADLESS) || defined(LPZ_TIMING_ONLY)
/* boot3 changes the code before the game's heap exists.  The matching live
 * frame-time globals are initialized by the game later, so update them here
 * after the third display buffer has been registered. */
static int apply_live_fps(pid_t pid, FILE *f) {
  #ifdef LPZ_TIMING_ONLY
  #if defined(GK_DRS40) && defined(GK_MENU)
  const uint32_t target_fps = (uint32_t)gk_session_fps();   /* the menu's target, as boot3 applied it */
  #elif defined(GK_DRS40)
  const uint32_t target_fps = 40;
  #else
  const uint32_t target_fps = 60;
  #endif
  #else
  struct fps_compat cfg;
  if (fps_compat_load(FPS_COMPAT_PATH, &cfg) != 1) {
    fprintf(f, "live FPS: fps.txt missing or invalid; refusing injection\n");
    return 0;
  }
  const uint32_t target_fps = cfg.fps;
  #endif
  struct live_site { uint32_t rva; uint8_t len, old[4], patch[4]; } site[] = {
    {0xabab49cu, 4, {0}, {0x3e,0xc3,0xae,0x39}},
    {0xabab4a0u, 4, {0}, {0x3e,0xc3,0xae,0x39}},
    {0xe3be220u, 4, {0}, {0}},
    {0xe7bbb08u, 1, {0}, {0xff}}
  };
  uint32_t want = 1000000u / target_fps;
  memcpy(site[2].patch, &want, 4);
  uint32_t current = 0;
  for (int attempt = 0; attempt < 50; attempt++) {
    if (!kernel_proc_copyout(pid, BASE + site[2].rva, &current, 4) && current) break;
    usleep(100000);
  }
  if (current == 0 || current > 500000) {
    fprintf(f, "live FPS: target frame time uninitialized or implausible (%u us)\n", current);
    return 0;
  }
  for (size_t i = 0; i < sizeof site / sizeof site[0]; i++)
    if (kernel_proc_copyout(pid, BASE + site[i].rva, site[i].old, site[i].len)) {
      fprintf(f, "live FPS: snapshot failed at %zu\n", i); return 0;
    }
  size_t written = 0;
  for (; written < sizeof site / sizeof site[0]; written++) {
    uint8_t check[4];
    if (kernel_proc_copyin(pid, site[written].patch, BASE + site[written].rva, site[written].len) ||
        kernel_proc_copyout(pid, BASE + site[written].rva, check, site[written].len) ||
        memcmp(check, site[written].patch, site[written].len)) goto rollback;
  }
  fprintf(f, "live FPS: cap=%u target=%u us and fwTimer floors verified\n", target_fps, want);
  return 1;
rollback:
  /* A failed copy may have written some bytes, so restore that site too. */
  written++;
  while (written) {
    struct live_site *s = &site[--written];
    kernel_proc_copyin(pid, s->old, BASE + s->rva, s->len);
  }
  fprintf(f, "live FPS: write/readback failed; rollback attempted\n");
  return 0;
}
#endif

/* ---------------------------------------------------------------- descritores GFX10 */
static uint64_t g_va, g_game[2], g_gen;
static int g_hdr;
static uint32_t g_disp_fmt = 56;   /* buffers de tela: 56 = 8_8_8_8 (SDR, formato 28 do jogo); 50 = 2_10_10_10 (HDR, formato 24) */   /* g_gen: 3o buffer de tela (boot3) */
static uint64_t img_addr(int i) { return g_va + MP_OFF_IMAGES + MP_IMAGES[i].off; }
static void tdesc(uint32_t *d, uint64_t addr, uint32_t w, uint32_t h, uint32_t layers, uint32_t fmt, uint32_t sw) {
  d[0] = (uint32_t)(addr >> 8);
  d[1] = ((uint32_t)(addr >> 40) & 0xff) | (fmt << 20) | (((w - 1) & 3u) << 30);
  d[2] = ((w - 1) >> 2) | ((h - 1) << 14) | 0x80000000u;     /* ALTURA no bit 14 (como o ps5vk) */
  d[3] = 0xfacu | (sw << 20) | ((layers > 1 ? 13u : 9u) << 28);
  d[4] = layers > 1 ? layers - 1 : 0; d[5] = 0x00400000u; d[6] = 0; d[7] = 0;   /* nivel unico */
}
static void image_desc(uint32_t *d, int img, int k) {
  if (img == MP_GAME_PREV || img == MP_GAME_CUR) {             /* buffer de tela do jogo: 4K, R_X */
    uint64_t a = img == MP_GAME_PREV ? g_game[1 - k] : g_game[k];
    tdesc(d, a, 3840, 2160, 1, g_disp_fmt, 27);
  } else if (img == MP_IMG_OUT) {                                /* 3o buffer de tela (nosso) */
    tdesc(d, g_gen, 3840, 2160, 1, g_disp_fmt, 27);
  } else {
    const struct mp_image *im = &MP_IMAGES[img];
    /* These colour intermediates hold display-encoded pixels. In HDR they
     * use the game's 2:10:10:10 format; raw diagnostic snapshots stay RGBA8. */
    uint32_t fmt = im->fmt;
    if (g_hdr && fmt == 56 && img != MP_IMG_SNAP0 && img != MP_IMG_SNAP1) fmt = g_disp_fmt;
    tdesc(d, img_addr(img), im->w, im->h, im->layers, fmt, 0);
  }
}
/* tabela de um passe: S = 0x60 (T# em +0, S# em +0x50), I = 0x20, B = 0x10 */
static uint32_t build_table(uint32_t *t, const struct mp_pass *p, int k) {
  uint32_t at = 0;
  for (int i = 0; i < p->nbind; i++) {
    uint32_t *d = t + at / 4;
    if (p->type[i] == 'S') {
      image_desc(d, p->img[i], k);
      d[20] = 0x92u; d[21] = 0x00fff000u; d[22] = 0x09500000u; d[23] = 0;      /* sampler linear, clamp */
      at += 0x60;
    } else if (p->type[i] == 'I') {
      image_desc(d, p->img[i], k); at += 0x20;
    } else {
      int ui = p->img[i] == MP_UI_BIND;
      uint64_t w = g_va + (ui ? MP_OFF_UI : MP_OFF_WEIGHTS);
      d[0] = (uint32_t)w; d[1] = (uint32_t)(w >> 32) & 0xffff; d[2] = ui ? 4096 + FONT_LEN : MP_WEIGHTS_BYTES; d[3] = 0x31016facu;
      at += 0x10;
    }
  }
  return at;
}
/* ---------------------------------------------------------------- PM4 */
static uint32_t *sh(uint32_t *at, uint32_t reg, int n, const uint32_t *v) {
  at[0] = 0xc0007600u | ((uint32_t)n << 16); at[1] = (reg - 0xb000u) / 4u;
  for (int i = 0; i < n; i++) at[2 + i] = v[i];
  return at + 2 + n;
}
/* espera tudo antes terminar: RELEASE_MEM (flush) grava val, WAIT_REG_MEM espera val.
 * Os valores sobem ao longo da lista (0x1000, 0x1001...), entao um valor antigo nunca
 * satisfaz a espera, nem de um quadro para o outro. (forma ja provada no gen60/interp) */
static uint32_t *barrier_gcr(uint32_t *at, uint64_t mk, uint32_t val, uint32_t gcr) {
  at[0] = 0xc0000000u | (6u << 16) | (0x49u << 8); at[1] = (gcr << 12) | (5u << 8) | 20u;
  at[2] = 0x20000000u; at[3] = (uint32_t)mk; at[4] = (uint32_t)(mk >> 32); at[5] = val; at[6] = 0; at[7] = 0; at += 8;
  at[0] = 0xc0053c00u; at[1] = 3u | (1u << 4); at[2] = (uint32_t)mk; at[3] = (uint32_t)(mk >> 32); at[4] = val; at[5] = 0xffffffffu; at[6] = 4;
  return at + 7;
}
/* RELEASE_MEM's GCR_CNTL: 0x30c = GLV_INV | GL1_INV | GL2_INV | GL2_WB, the whole L2 written back and emptied */
static uint32_t *barrier(uint32_t *at, uint64_t mk, uint32_t val) { return barrier_gcr(at, mk, val, 0x30cu); }
/* Between the passes of one list (lsfg_build.h lp_emit): the same wait for the pass before, but only the per-CU vector
 * caches and GL1 invalidated (0x00c), not the L2. Every GPU access goes through the one L2, so a pass sees what the one
 * before it wrote; only the display and the CPU need the L2 written back, and the full barrier at the start and the end of
 * every list does that. The full write-back after each of the ~110 passes sent every pass's reads to memory.
 * /data/lpz/switches/heavy-barriers (read at load): the full barrier after every pass, as before. */
#define GK_HEAVY_BAR_FLAG "/data/lpz/switches/heavy-barriers"
static int g_light_bar;
static uint32_t *barrier_pass(uint32_t *at, uint64_t mk, uint32_t val) { return barrier_gcr(at, mk, val, g_light_bar ? 0x00cu : 0x30cu); }
static uint32_t *g_push_at;   /* onde os push constants do ultimo passe foram escritos */
static uint32_t *emit_pass(uint32_t *at, int pi, uint64_t table, uint64_t mk, uint32_t val) {
  const struct mp_pass *p = &MP_PASSES[pi];
  const struct mp_kernel *kk = &MP_KERNELS[p->k];
  uint64_t cva = g_va + MP_OFF_CODE + kk->off;
  uint32_t v[16];
  v[0] = 8; v[1] = 8; v[2] = kk->nz;                    at = sh(at, 0xb81c, 3, v);
  v[0] = (uint32_t)(cva >> 8); v[1] = (uint32_t)(cva >> 40); at = sh(at, 0xb830, 2, v);
  v[0] = kk->rsrc1; v[1] = kk->rsrc2;                  at = sh(at, 0xb848, 2, v);
  v[0] = 0; v[1] = 0; v[2] = (uint32_t)table;
  uint32_t n = 3;
  if (p->mode == 1) {                                             /* captura: push = endereco da copia */
    int first = 0; while (MP_PASSES[first].mode != 1) first++;
    int which = pi == first ? 0 : 1;
    uint64_t a = img_addr(which ? MP_IMG_SNAP1 : MP_IMG_SNAP0);
    v[n++] = (uint32_t)a; v[n++] = (uint32_t)(a >> 32);
  } else {
    for (int i = 0; i < p->npush; i++) v[n++] = p->push[i];
  }
  g_push_at = at + 2 + 3;
  at = sh(at, 0xb900, (int)n, v);
  at[0] = 0xc0000000u | (3u << 16) | (0x15u << 8);
  at[1] = p->gx; at[2] = p->gy; at[3] = 1; at[4] = 0x1u | 0x40u | 0x8000u; at += 5;
  at[0] = 0xc0000000u | (0x46u << 8); at[1] = 0x407u; at += 2;
  return barrier(at, mk, val);
}
/* lista de um quadro: k = indice do buffer atual; foto = passes de captura em vez da copia */
static uint32_t g_ov_off[2][3], g_ov_solo[2], g_rc_off[2];
static uint32_t build_stream(uint32_t *w, int k, int foto, int solo) {
  int ovj = 0;
  uint64_t mk = g_va + MP_OFF_MARK;
  uint32_t *at = w, v[4];
  uint32_t val = 0x1000;
  at = barrier(at, mk, val++);                                     /* espera o quadro do jogo */
  v[0] = 0; v[1] = 0; v[2] = 0;                         at = sh(at, 0xb810, 3, v);
  v[0] = 0;                                             at = sh(at, 0xb854, 1, v);
  v[0] = 0;                                             at = sh(at, 0xb8a0, 1, v);
  v[0] = 0xffffffffu; v[1] = 0xffffffffu;               at = sh(at, 0xb858, 2, v);
  v[0] = 0; v[1] = 0;                                   at = sh(at, 0xb864, 2, v);
  v[0] = 0; v[1] = 0; v[2] = 0; v[3] = 0;               at = sh(at, 0xb890, 4, v);
#ifdef ORDER
  static const int order[] = {ORDER};
  for (unsigned oi = 0; oi < (foto ? sizeof order / sizeof order[0] : (unsigned)MP_NPASSES); oi++) {
    int i = foto ? order[oi] : (int)oi;
#else
  for (int i = 0; i < MP_NPASSES; i++) {
#endif
    const struct mp_pass *p = &MP_PASSES[i];
    if (solo != (p->mode == 4)) continue;     /* modo 4: lista "so o jogo" (frame gen desligada) */
    if (p->mode == 1 && !foto) continue;
    if (p->mode == 2 && foto) continue;
#ifndef ORDER
    if (p->mode == 3) continue;
#endif
    uint64_t table = g_va + MP_OFF_TABLES + (uint64_t)k * 0x10000 + (uint64_t)i * 0x300;
    if (foto && i >= NPASS_FOTO && p->mode == 0) continue;
    if (!foto && p->mode == 3) continue;     /* depuracao: so os primeiros passes */
    at = emit_pass(at, i, table, mk, 0x1000 + 1 + (uint32_t)i);
    if (p->k == MP_OVERLAY_K && solo) g_ov_solo[k] = (uint32_t)(g_push_at - w);
    else if (p->k == MP_OVERLAY_K && !foto && ovj < 3) g_ov_off[k][ovj++] = (uint32_t)(g_push_at - w);
    if (p->k == MP_RCAS_K && !foto && !solo) g_rc_off[k] = (uint32_t)(g_push_at - w);
  }
  if (foto) {                                                      /* sinal de fim para o injetor */
    uint64_t m2 = mk + 64;
    at[0] = 0xc0000000u | (6u << 16) | (0x49u << 8); at[1] = (0x30cu << 12) | (5u << 8) | 20u;
    at[2] = 0x20000000u; at[3] = (uint32_t)m2; at[4] = (uint32_t)(m2 >> 32); at[5] = MH_DONE_VALUE; at[6] = 0; at[7] = 0; at += 8;
  }
  return (uint32_t)(at - w);
}
/* envio pela area de passagem: copyin na memoria comum, a rotina no jogo copia para a GPU */
static uint64_t g_stg; static uint32_t g_seq;
static int upload(pid_t pid, uint64_t va, const void *src, uint64_t len, FILE *f, const char *what) {
  uint64_t off = va - g_va, done = 0; int rc = 0;
  while (done < len && !rc) {
    uint64_t n = len - done < MH_STG_SIZE ? len - done : MH_STG_SIZE, n8 = (n + 7) & ~7ULL;
    if (kernel_proc_copyin(pid, (const uint8_t *)src + done, g_stg, n)) { rc = -1; break; }
    uint64_t req[2] = {off + done, n8}; uint32_t seq = ++g_seq;
    kernel_proc_copyin(pid, req, MH_STATE_ADDR + __builtin_offsetof(struct mh_state, copy_off), 16);
    kernel_proc_copyin(pid, &seq, MH_STATE_ADDR + __builtin_offsetof(struct mh_state, copy_seq), 4);
    int w = 0; uint32_t d = 0;
    for (; w < 200; w++) { usleep(10000); kernel_proc_copyout(pid, MH_STATE_ADDR + __builtin_offsetof(struct mh_state, copy_done), &d, 4); if (d == seq) break; }
    if (d != seq) rc = -2;
    done += n;
  }
  fprintf(f, "envio %-8s %8lu bytes -> %#lx rc=%d\n", what, len, va, rc);
  return rc;
}
static void dump(pid_t pid, uint64_t va, uint64_t len, const char *path) {
  uint8_t *b = malloc(len); if (!b) return;
  if (!kernel_proc_copyout(pid, va, b, len)) { FILE *o = fopen(path, "wb"); if (o) { fwrite(b, 1, len, o); fclose(o); } }
  free(b);
}

#include "lsfg_build.h"
/* contador de FPS: mede no segundo que passou e le /data/lpz/config.txt (fps_na_tela=0|1) */
static uint64_t g_lc, g_lg, g_lt;
static void ov_update(pid_t pid, struct mh_state *s) {
  struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
  uint64_t now = (uint64_t)ts.tv_sec * 1000000ULL + (uint64_t)ts.tv_nsec / 1000ULL;
  uint32_t on = (uint32_t)g_set.fps;
#ifdef GK_MENU
  if (on) on |= (uint32_t)gk_session_fps() << 8 | (gk_lock_active() ? 0x10000u : 0u);
#endif
  if (g_lt && now > g_lt) {
    double dt = (now - g_lt) / 1e6;
    /* mesma ordem da struct: ov_on, ov_real10, ov_tela10 */
    uint32_t v[3] = {on, (uint32_t)((s->calls - g_lc) * 10.0 / dt + 0.5), (uint32_t)((s->calls - g_lc + s->gen_frames - g_lg) * 10.0 / dt + 0.5)};
    kernel_proc_copyin(pid, v, MH_STATE_ADDR + __builtin_offsetof(struct mh_state, ov_on), sizeof v);
#ifdef GK_MENU
    int drs = 0;
#ifdef GK_DRS40
    { float sc; memcpy(&sc, &s->drs_scale_bits, sizeof sc); if (sc > 0.2f && sc <= 1.0f) drs = (int)(sc * 100.0f + 0.5f); }
#endif
    if (on) gk_bar_update(pid, v[1], v[2], drs);
#endif
  }
  g_lc = s->calls; g_lg = s->gen_frames; g_lt = now;
}
#ifdef GK_DRS40
static void drs40_tick(struct drs40_ctrl *c, pid_t pid, FILE *f,
                       const struct mh_state *s, int paused) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  uint64_t now = (uint64_t)ts.tv_sec * 1000000ULL + (uint64_t)ts.tv_nsec / 1000;
  int active = s->stage == 5 && !paused && !s->focus_pause &&
               s->gen_frames > 10 && s->fg_on && !g_vg_hold;
  unsigned fps = 0, prior = c->pct;
  int move = drs40_step(c, now, s->calls, active, &fps);
  if (!move) {
    if (fps && c->samples % 5 == 0)
      fprintf(f, "DRS40 sample: real=%.2f FPS, internal scale=%u%%\n", fps / 1000.0, c->pct);
    return;
  }
  const uint32_t expected = drs40_scale_bits(prior);
  const uint32_t wanted = drs40_scale_bits(c->pct);
  uint32_t found = 0, check = 0;
  const uint64_t addr = MH_STATE_ADDR + __builtin_offsetof(struct mh_state, drs_scale_bits);
  int alive = find_game() == pid;
  int read_ok = alive && !kernel_proc_copyout(pid, addr, &found, sizeof found);
  int write_attempted = 0, write_ok = 0;
  if (read_ok && found == expected) {
    write_attempted = 1;
    write_ok = !kernel_proc_copyin(pid, &wanted, addr, sizeof wanted) &&
               !kernel_proc_copyout(pid, addr, &check, sizeof check) && check == wanted;
  }
  if (!write_ok) {
    /* An unexpected value means another writer or a partial copy. Do not
     * keep adapting an unknown game state. */
    if (write_attempted && find_game() == pid) kernel_proc_copyin(pid, &expected, addr, sizeof expected);
    unsigned attempted = c->pct;
    c->pct = prior;
    c->cooldown_windows = 0xffffffffu;
    fprintf(f, "DRS40 disabled: scale write/readback failed or game exited (old=%u new=%u found=%#x check=%#x)\n",
            prior, attempted, found, check);
    return;
  }
  fprintf(f, "DRS40: real=%.2f FPS, internal scale %u -> %u%% (4K output unchanged)\n",
          fps / 1000.0, prior, c->pct);
  gk_cf_push(pid);   /* the character fix follows the render size */
}
#endif
/* diagnostico de ritmo: intervalos entre entregas do jogo e estado da fila de exibicao */
static double g_tsc_mhz;
static uint64_t rd_tsc(void) { uint32_t lo, hi; __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi)); return ((uint64_t)hi << 32) | lo; }
static void pace_report(FILE *f, struct mh_state *s) {
  if (!g_tsc_mhz) { uint64_t a = rd_tsc(); usleep(200000); g_tsc_mhz = (rd_tsc() - a) / 200000.0; }
  uint32_t n = s->ring_i < 32 ? s->ring_i : 32, i0 = s->ring_i - n;
  if (n < 3) return;
  char ln[1600]; int k = snprintf(ln, sizeof ln, "ritmo (ms entre entregas):");
  for (uint32_t j = 1; j < n; j++) {
    uint32_t a = (i0 + j - 1) & 31, b = (i0 + j) & 31;
    k += snprintf(ln + k, sizeof ln - k, " %.1f", (s->ring[b].tsc - s->ring[a].tsc) / g_tsc_mhz / 1000.0);
  }
  fprintf(f, "%s\n", ln);
  k = snprintf(ln, sizeof ln, "queue: flips/delivery,pending,display:");
  for (uint32_t j = 1; j < n; j++) {
    uint32_t a = (i0 + j - 1) & 31, b = (i0 + j) & 31;
    k += snprintf(ln + k, sizeof ln - k, " %lu,%u,%u", s->ring[b].flips - s->ring[a].flips, s->ring[b].pending, s->ring[b].curbuf);
  }
  fprintf(f, "%s\n", ln);
  k = snprintf(ln, sizeof ln, "limitador fila_max=%d: espera_us,pend_depois,gcq:", s->fila_max);
  for (uint32_t j = 1; j < n; j++) { uint32_t b = (i0 + j) & 31; k += snprintf(ln + k, sizeof ln - k, " %u,%u,%u", s->ring[b].wait_us, s->ring[b].pend_after, s->ring[b].gcq); }
  fprintf(f, "%s\n", ln);
  fprintf(f, "limitador: esperas=%lu media_us=%lu estouros=%lu\n", s->lat_waits, s->lat_waits ? s->lat_wait_us / s->lat_waits : 0, s->lat_timeouts);
  k = snprintf(ln, sizeof ln, "ms entre trocas exibidas:");
  for (uint32_t j = 1; j < n; j++) {
    uint32_t a = (i0 + j - 1) & 31, b = (i0 + j) & 31;
    if (s->ring[b].last_flip_tsc != s->ring[a].last_flip_tsc)
      k += snprintf(ln + k, sizeof ln - k, " %.1f", (s->ring[b].last_flip_tsc - s->ring[a].last_flip_tsc) / g_tsc_mhz / 1000.0);
  }
  fprintf(f, "%s\n", ln);
}
/* contador continuo de tropecos: entrega do jogo que nao virou exatamente 2 trocas na tela (com a frame gen ligada,
 * cada quadro do jogo = gerado + real; 3 + 1 = um quadro 50 ms e o seguinte 16,7 ms). Relatorio a cada 30 s. */
static uint32_t g_tr_last; static uint64_t g_tr_n, g_tr_bad;
/* detalhe de cada tropeco (para achar a causa): ate 40 linhas por relatorio de 30 s, em /data/lpz/tropecos.txt
 *   jogo_ms  = intervalo entre esta entrega do jogo e a anterior (33,3 = normal; maior = o proprio jogo atrasou)
 *   antes_ms = o intervalo da entrega anterior;  trocas = trocas na tela entre as duas (2 = certo)
 *   pend/pos = quadros pendentes na fila ao chegar / depois do limitador;  espera = us que o limitador segurou
 *   gcq      = estado da fila de comandos do jogo;  tela = buffer na tela */
static FILE *g_trf; static uint32_t g_trf_lines, g_dbl_last;
/* tempo do jogo entre entregas, separado por frame gen [0] desligada / [1] ligada: total, atrasadas (> 34,5 ms) e soma */
static uint64_t g_it_n[2], g_it_late[2]; static double g_it_sum[2], g_it_max[2];
static void trip_sample(struct mh_state *s) {
  if (s->ring_i < 3) { g_tr_last = s->ring_i; return; }
  if (!g_tsc_mhz) { uint64_t a0 = rd_tsc(); usleep(200000); g_tsc_mhz = (rd_tsc() - a0) / 200000.0; }
  uint32_t from = s->ring_i - g_tr_last > 30 ? s->ring_i - 30 : g_tr_last;
  int on = s->fg_on ? 1 : 0;
  for (uint32_t i = from + 1; i < s->ring_i; i++) {
    uint32_t a = (i - 1) & 31, b = i & 31, z = (i - 2) & 31;
    double ms = (s->ring[b].tsc - s->ring[a].tsc) / g_tsc_mhz / 1000.0;
    if (ms > 0 && ms < 200) { g_it_n[on]++; g_it_sum[on] += ms; if (ms > 34.5) g_it_late[on]++; if (ms > g_it_max[on]) g_it_max[on] = ms; }
    if (!on) continue;
    uint64_t d = s->ring[b].flips - s->ring[a].flips;
    g_tr_n++;
    if (d != 2) {
      g_tr_bad++;
      if (g_trf && g_trf_lines < 40) {
        g_trf_lines++;
        fprintf(g_trf, "game_ms=%.1f before_ms=%.1f flips=%lu pend=%u pos=%u wait=%u gcq=%u display=%u\n",
                (s->ring[b].tsc - s->ring[a].tsc) / g_tsc_mhz / 1000.0, (s->ring[a].tsc - s->ring[z].tsc) / g_tsc_mhz / 1000.0,
                d, s->ring[b].pending, s->ring[b].pend_after, s->ring[b].wait_us, s->ring[b].gcq, s->ring[b].curbuf);
      }
    }
  }
  g_tr_last = s->ring_i - 1;
}
static void trip_report(FILE *f, int t, struct mh_state *s) {
  for (int k = 0; k < 2; k++) if (g_it_n[k]) {
    fprintf(f, "t=%d game frame time (frame gen %s): average %.1f ms, max %.1f ms, late %.1f%% (%lu of %lu)\n", t, k ? "ON" : "off",
            g_it_sum[k] / g_it_n[k], g_it_max[k], 100.0 * g_it_late[k] / g_it_n[k], g_it_late[k], g_it_n[k]);
    g_it_n[k] = g_it_late[k] = 0; g_it_sum[k] = g_it_max[k] = 0;
  }
  if (!g_tr_n) return;
  fprintf(f, "t=%d stutters: %lu in %lu game frames (%.1f%%), queue_max=%d, extra frames: %u\n", t, g_tr_bad / 2, g_tr_n, 100.0 * g_tr_bad / 2 / g_tr_n, s->fila_max, s->dbl_frames - g_dbl_last);
  g_dbl_last = s->dbl_frames;
  if (!g_trf) g_trf = fopen("/data/lpz/tropecos.txt", "w");
  if (g_trf) { fprintf(g_trf, "--- t=%d: %lu de %lu entregas fora de 2 trocas, fila_max=%d\n", t, g_tr_bad, g_tr_n, s->fila_max); fflush(g_trf); }
  g_trf_lines = 0;
  g_tr_n = g_tr_bad = 0;
}
/* publica no estado do jogo as listas (slots) e liga (stage 5) */
static void pipe_publish(pid_t pid, struct mh_state *s) {
#define PUB(field) kernel_proc_copyin(pid, &s->field, MH_STATE_ADDR + __builtin_offsetof(struct mh_state, field), sizeof s->field)
  PUB(slot_words); PUB(slot_ov); PUB(slot_rc); PUB(slot_cap); PUB(off_stream); PUB(off_ui); PUB(nvar); PUB(solo0); PUB(pipe_kind);
  s->dbl_pend_max = g_set.fila > 0 ? (uint32_t)g_set.fila : 4;   /* quadro extra: so com a fila ate o nivel normal */
  PUB(off_dbl); PUB(dbl_words); PUB(dbl_ov); PUB(gen_idx2); PUB(dbl_ticks); PUB(dbl_pend_max); PUB(dbl_on);
  uint32_t z = 0; kernel_proc_copyin(pid, &z, MH_STATE_ADDR + __builtin_offsetof(struct mh_state, hist), 4);
  apply_live(pid); ui_push(pid);
  int32_t st = 5; kernel_proc_copyin(pid, &st, MH_STATE_ADDR + __builtin_offsetof(struct mh_state, stage), 4);
#undef PUB
}
/* modo Lossless (LSFG): codigo, constantes, tabelas (k, h, passe), listas (k, h) + so jogo, fonte, imagem preta */
static int ext_scan(pid_t pid, FILE *f);
static uint32_t g_ext_cnt[2];
static int ext_ready(void) { return g_ext_addr[0] && g_ext_addr[1] && g_ext_cnt[0] >= 30 && g_ext_cnt[1] >= 60; }
/* the game textures must fit the pipe's own vector/depth buffers: the vg_* shaders index them as y * EW + x, so a larger
 * texture would write past them. The 60% pipes (LH50, LG50, MG = Balanced) size them for 2304x1296; the rest for 67% */
static int ext_fits(const struct lp_pipe *p) {
  int p60 = p == &LH50 || p == &LG50 || p == &MG || p == &MGV;
  return g_ext_w[0] <= (p60 ? 2304u : 2580u) && g_ext_h[0] <= (p60 ? 1296u : 1452u);
}
static uint32_t g_cf_win[4];   /* the character fix's centre window last pushed (logged with the fix's state) */
#ifdef GK_CHARFIX
/* the character fix's values in EXTB (gk/gk_charfix.h), read by the passes every frame: e[12], e[13] the render size of
 * the dynamic resolution (the game draws into the top-left corner of its targets below 50%; 0 = measure it), e[14]
 * debug tint, e[15] on; e[26..29] the centre window (GK_CF_WIN_FILE). Pushed after the upload, on the menu switch and on
 * each DRS40 step. */
static void gk_cf_push(pid_t pid) {
  if (!g_lp || !g_lp->cf || g_cf_extb < 0 || !g_va) return;
  uint32_t v[4] = {0, 0, access(GK_CF_DEBUG_FLAG, F_OK) == 0, (uint32_t)g_cf_on};
#ifdef GK_DRS40
  uint32_t bits = 0; float sc = 0;
  if (!kernel_proc_copyout(pid, MH_STATE_ADDR + __builtin_offsetof(struct mh_state, drs_scale_bits), &bits, 4)) memcpy(&sc, &bits, 4);
  if (sc > 0.2f && sc <= 1.0f) { v[0] = (uint32_t)(3840.0f * sc + 0.5f); v[1] = (uint32_t)(2160.0f * sc + 0.5f); }
#endif
  kernel_proc_copyin(pid, v, lp_img_addr(g_cf_extb) + 4 * GK_CF_E_RW, sizeof v);
  /* the centre window (GK_CF_WIN_FILE): four numbers in 1/1000, left < right, top < bottom; anything else: the default */
  uint32_t w[4] = GK_CF_WIN_DEFAULT;
  FILE *wf = fopen(GK_CF_WIN_FILE, "r");
  if (wf) {
    unsigned a[4];
    if (fscanf(wf, "%u %u %u %u", &a[0], &a[1], &a[2], &a[3]) == 4 && a[0] < a[1] && a[1] <= 1000 && a[2] < a[3] && a[3] <= 1000)
      for (int i = 0; i < 4; i++) w[i] = a[i];
    fclose(wf);
  }
  memcpy(g_cf_win, w, sizeof w);
  kernel_proc_copyin(pid, w, lp_img_addr(g_cf_extb) + 4 * GK_CF_E_WIN, sizeof w);
}
#else
static void gk_cf_push(pid_t pid) { (void)pid; }
#endif
#ifdef GK_POST
/* UI mask and scene cuts (gk/gk_post.h): UIB's control words and histograms cleared, the switches in word 3 */
static int g_po_ready;   /* UIB initialised in this pipe */
/* word 3: the switch files' passes, as the menu has them, and the debug tint */
static uint32_t gk_po_word(void) { return g_po_en & ((g_hud_on ? 1u : 0u) | (g_cuts_on ? 2u : 0u) | 4u); }
static int gk_hud_live(void) { return g_po_ready && g_lp == &LG50 && (gk_po_word() & 1u); }
static void gk_po_push(pid_t pid, FILE *f) {
  g_po_ready = 0;
  if (g_lp != &LG50 || g_po_img < 0 || !g_va) return;
  static uint32_t w[256];
  memset(w, 0, sizeof w); w[3] = gk_po_word();
  g_po_ready = kernel_proc_copyin(pid, w, lp_img_addr(g_po_img), sizeof w) == 0;
  fprintf(f, "UI mask and scene cuts: control words set (switches %#x) ok=%d, UI layer %#lx\n", w[3], g_po_ready, g_ext_addr[7]);
  gk_sharp_push(pid);   /* byte 7: the sharpening and colour leave the HUD alone */
}
/* the menu switched the HUD mask or the cuts: UIB word 3, read by the passes every frame */
static void gk_po_live(pid_t pid) {
  if (!g_po_ready || g_lp != &LG50) return;
  uint32_t v = gk_po_word();
  kernel_proc_copyin(pid, &v, lp_img_addr(g_po_img) + 3 * 4, 4);
}
/* once every 10 s in the log: what the passes did since the last line */
static void gk_po_log(pid_t pid, FILE *f, int t) {
  if (!g_po_ready || g_lp != &LG50) return;
  uint32_t w[19]; static uint32_t prev[19];
  if (kernel_proc_copyout(pid, lp_img_addr(g_po_img), w, sizeof w)) return;
  float hi; memcpy(&hi, &w[7], 4);
  fprintf(f, "t=%d UI mask: used in %u of %u frames, coverage now %.1f %%; scene cuts: %u (highest distance %.2f; distances by 0.1:",
          t, w[5] - prev[5], w[6] - prev[6], w[18] * 100.0 / (3840.0 * 2160.0), w[4] - prev[4], hi);
  for (int b = 8; b < 18; b++) fprintf(f, " %u", w[b] - prev[b]);
  fprintf(f, ")\n");
  memcpy(prev, w, sizeof w);
  uint32_t z = 0; kernel_proc_copyin(pid, &z, lp_img_addr(g_po_img) + 7 * 4, 4);
}
#endif
static int lsfg_upload(pid_t pid, FILE *f, struct mh_state *s) {
  g_va = s->va; g_lp = LP_PIPES[s->pipe_kind - 1];
  g_vg_hold = 0;
  if (g_lp->cf) {   /* the character fix reads the game's vectors and depth: a full search when the quick one missed one */
    if (!g_ext_addr[0] || !g_ext_addr[1]) { fprintf(f, "character fix: vectors or depth not found yet; full search\n"); ext_scan(pid, f); }
    fprintf(f, "character fix: vectors %#lx %ux%u, depth %#lx %ux%u, other depth %#lx%s\n", g_ext_addr[0], g_ext_w[0], g_ext_h[0],
            g_ext_addr[1], g_ext_w[1], g_ext_h[1], g_ext_addr[6],
            !g_ext_addr[0] || !g_ext_addr[1] ? " - missing: the fix stays idle" :
            g_ext_w[0] > 2304 || g_ext_h[0] > 1296 ? " - larger than 2304x1296: the fix stays idle" : "");
  }
  if (g_lp->need_ext && !g_ext_addr[0] && !ext_scan(pid, f)) { fprintf(f, "game vectors: textures not found\n"); return 0; }
  if (g_lp->need_ext && !ext_ready()) {                 /* tela de carregamento: as texturas ainda sao provisorias */
    g_vg_hold = 1; fprintf(f, "game vectors: waiting for the game to load (vectors %u, depth %u references)\n", g_ext_cnt[0], g_ext_cnt[1]);
    notify("LPZ Framegen: waiting for the game to load");
  }
  /* size limit only for the definitive textures. While the game loads (hold) the provisional ones are never read by the GPU
   * and can be larger (2304x1312 on the loading screen at 60%, issue #11); the search after loading checks the size again */
  if (g_lp->need_ext && (!g_ext_addr[0] || !g_ext_addr[1] || (!g_vg_hold && !ext_fits(g_lp)))) { fprintf(f, "game vectors: unexpected textures (%ux%u)\n", g_ext_w[0], g_ext_h[0]); return 0; }
  uint64_t tbl_bytes = 2ULL * LP_NVAR * g_lp->npasses * (uint64_t)g_lp->table_sz;
  uint8_t *code = malloc(g_lp->code_len), *tables = calloc(1, tbl_bytes), *streams = calloc(1, 8 * MH_STREAM_SLOT);
  if (!code || !tables || !streams) { free(code); free(tables); free(streams); return 0; }
  memcpy(code, g_lp->code, g_lp->code_len);
  uint32_t hi = (uint32_t)(g_va >> 32);
  for (unsigned j = 0; j < g_lp->nhipatch; j++) { uint32_t *w = (uint32_t *)code + g_lp->hipatch[j]; *w = (*w & 0xffff0000u) | (hi & 0xffffu); }
  for (int k = 0; k < 2; k++) for (int h = 0; h < LP_NVAR; h++) for (uint32_t p = 0; p < g_lp->npasses; p++)
    lp_build_table((uint32_t *)(tables + ((uint64_t)(k * LP_NVAR + h) * g_lp->npasses + p) * (uint64_t)g_lp->table_sz), &g_lp->passes[p], k);
  memset(s->slot_words, 0, sizeof s->slot_words); memset(s->slot_ov, 0, sizeof s->slot_ov); memset(s->slot_rc, 0, sizeof s->slot_rc);
  memset(s->slot_cap, 0, sizeof s->slot_cap);
  g_prof_on = access(GK_PROF_FLAG, F_OK) == 0; g_prof_n = 0;
  g_light_bar = access(GK_HEAVY_BAR_FLAG, F_OK) != 0;
  fprintf(f, "barriers between passes: %s\n", g_light_bar ? "light (no L2 write-back; full barrier at each list's start and end)"
                                                         : "full (" GK_HEAVY_BAR_FLAG ")");
  for (int k = 0; k < 2; k++) {
    uint32_t ovn;
    for (int h = 0; h < LP_NVAR; h++) {
      int slot = k * LP_NVAR + h;
      s->slot_words[slot] = lp_build_stream((uint32_t *)(streams + slot * MH_STREAM_SLOT), k, h, 0, s->slot_ov[slot], &ovn, s->slot_cap[slot]);
    }
    s->slot_words[6 + k] = lp_build_stream((uint32_t *)(streams + (6 + k) * MH_STREAM_SLOT), k, 0, 1, s->slot_ov[6 + k], &ovn, s->slot_cap[6 + k]);
  }
  s->off_stream = g_lp->off_stream; s->off_ui = g_lp->off_ui; s->nvar = LP_NVAR; s->solo0 = 6;
  fprintf(f, "LSFG lists: %u %u %u / %u %u %u  game only %u %u words (flow %dx%d)\n", s->slot_words[0], s->slot_words[1], s->slot_words[2],
          s->slot_words[3], s->slot_words[4], s->slot_words[5], s->slot_words[6], s->slot_words[7], g_lp->flow_w, g_lp->flow_h);
  if (g_prof_on) fprintf(f, "GPU profile on (%s): a timestamp after each of %u passes, per-pass times every 10 s\n", GK_PROF_FLAG, g_prof_n);
  int big = 0; for (int i = 0; i < 8; i++) if (s->slot_words[i] * 4 > MH_STREAM_SLOT) big = 1;
  static uint8_t zero[0x10000];
  int ok = !big &&
           upload(pid, g_va, code, g_lp->code_len, f, "codigo") == 0 &&
           upload(pid, g_va + g_lp->off_tables, tables, tbl_bytes, f, "tabelas") == 0 &&
           upload(pid, g_va + g_lp->off_mark, zero, 0x1000, f, "marcas") == 0 &&
           upload(pid, g_va + g_lp->off_const, g_lp->consts, g_lp->consts_len, f, "constantes") == 0 &&
           upload(pid, g_va + g_lp->off_stream, streams, 8 * MH_STREAM_SLOT, f, "listas") == 0 &&
           upload(pid, g_va + g_lp->off_ui + 4096, FONT, FONT_LEN, f, "fonte") == 0 &&
           upload(pid, lp_img_addr(g_lp->null_img), zero, 0x10000, f, "preta") == 0 &&
           (!g_lp->init || upload(pid, lp_img_addr(g_lp->init_img), g_lp->init, g_lp->init_len, f, "pesos") == 0);
  if (ok) { uint32_t a[4]; kernel_proc_copyout(pid, g_va, a, 16); ok = !memcmp(a, code, 16); fprintf(f, "conferencia ok=%d\n", ok); }
  free(code); free(tables); free(streams);
  if (ok && s->pipe_kind == 9) lp_dbl_setup(pid, f, s);   /* quadro extra (so com o 4o buffer) */
  if (ok) gk_cf_push(pid);
#ifdef GK_POST
  if (ok) gk_po_push(pid, f);
#endif
  if (ok) pipe_publish(pid, s);
  return ok;
}
static int pipe_upload(pid_t pid, FILE *f, struct mh_state *s) {
  g_vg_hold = 0;
  if (s->pipe_kind >= 1 && s->pipe_kind <= LP_NPIPES) return lsfg_upload(pid, f, s);
  int ok = 0;
  uint8_t *code = malloc(sizeof MP_CODE), *tables = calloc(1, 0x20000), *streams = calloc(1, 5 * MH_STREAM_SLOT);
  if (!code || !tables || !streams) { free(code); free(tables); free(streams); return 0; }
    g_va = s->va;
    memcpy(code, MP_CODE, sizeof MP_CODE);
    uint32_t hi = (uint32_t)(g_va >> 32);
    for (unsigned j = 0; j < sizeof MP_HIPATCH / 4; j++) { uint32_t *w = (uint32_t *)code + MP_HIPATCH[j]; *w = (*w & 0xffff0000u) | (hi & 0xffffu); }
    for (int k = 0; k < 2; k++)
      for (int p = 0; p < MP_NPASSES; p++) build_table((uint32_t *)(tables + k * 0x10000 + p * 0x300), &MP_PASSES[p], k);
    memset(s->slot_words, 0, sizeof s->slot_words); memset(s->slot_ov, 0, sizeof s->slot_ov); memset(s->slot_rc, 0, sizeof s->slot_rc);
    memset(s->slot_cap, 0, sizeof s->slot_cap);
    s->slot_words[0] = build_stream((uint32_t *)streams, 0, 0, 0);
    s->slot_words[1] = build_stream((uint32_t *)(streams + MH_STREAM_SLOT), 1, 0, 0);
    s->slot_words[2] = build_stream((uint32_t *)(streams + 2 * MH_STREAM_SLOT), 0, 1, 0);
    s->slot_words[3] = build_stream((uint32_t *)(streams + 3 * MH_STREAM_SLOT), 0, 0, 1);
    s->slot_words[4] = build_stream((uint32_t *)(streams + 4 * MH_STREAM_SLOT), 1, 0, 1);
    for (int k = 0; k < 2; k++) { s->slot_ov[k][0] = g_ov_off[k][0]; s->slot_ov[k][1] = g_ov_off[k][1]; s->slot_ov[k][2] = g_ov_off[k][2]; s->slot_ov[3 + k][0] = g_ov_solo[k]; s->slot_rc[k] = g_rc_off[k]; }
    s->off_stream = MP_OFF_STREAM; s->off_ui = MP_OFF_UI; s->nvar = 1; s->solo0 = 3; s->pipe_kind = 0;
    fprintf(f, "MihawkGen lists: k0=%u k1=%u snapshot=%u game only=%u/%u words\n", s->slot_words[0], s->slot_words[1], s->slot_words[2], s->slot_words[3], s->slot_words[4]);
    static uint8_t zero[0x1000];
    ok = upload(pid, g_va + MP_OFF_CODE, code, sizeof MP_CODE, f, "codigo") == 0 &&
         upload(pid, g_va + MP_OFF_TABLES, tables, 0x20000, f, "tabelas") == 0 &&
         upload(pid, g_va + MP_OFF_MARK, zero, sizeof zero, f, "marcas") == 0 &&
         upload(pid, g_va + MP_OFF_STREAM, streams, 5 * MH_STREAM_SLOT, f, "listas") == 0 &&
         upload(pid, g_va + MP_OFF_UI + 4096, FONT, FONT_LEN, f, "fonte") == 0 &&
         upload(pid, g_va + MP_OFF_WEIGHTS, WEIGHTS, WEIGHTS_LEN, f, "pesos") == 0;
    if (ok) {   /* confere uma amostra de cada regiao */
      uint32_t a[4];
      kernel_proc_copyout(pid, g_va + MP_OFF_CODE, a, 16); ok &= !memcmp(a, code, 16);
      kernel_proc_copyout(pid, g_va + MP_OFF_WEIGHTS + WEIGHTS_LEN - 16, a, 16); ok &= !memcmp(a, WEIGHTS + WEIGHTS_LEN - 16, 16);
      fprintf(f, "conferencia ok=%d\n", ok);
    }
    if (ok) {
      pipe_publish(pid, s);
    }
  free(code); free(tables); free(streams);
  return ok;
}
/* protecao contra queda na montagem de um modo: marcador com o tipo; apagado depois de 15 s gerando quadros */
#define MODE_GUARD "/data/lpz/modo_em_teste"
static int g_guard_msg = -2, g_guard_on, g_guard_t = -1; static uint64_t g_guard_frames;
static uint8_t g_kind_ok[16];   /* modes that already ran 15 s cleanly in this game session */
static void guard_set(uint32_t kind) {
  /* a mode that already proved itself this session is not re-armed: closing the game soon after switching back to it
   * (e.g. after the automatic capture) is not a crash of that mode (p12 -> p13: false alarm, settings forced to Balanced) */
  if (kind < 16 && g_kind_ok[kind]) { remove(MODE_GUARD); g_guard_on = 0; g_guard_t = 0; return; }
  FILE *gm = fopen(MODE_GUARD, "w"); if (gm) { fprintf(gm, "%u\n", kind); fclose(gm); }
  g_guard_on = 0; g_guard_t = -1;                        /* o laco principal arma a contagem */
}
static uint32_t want_kind(void) { if (g_set.modo == 8) return g_has_mgv ? 10u : 9u;
  if (!g_has_lsfg) return g_set.modo == 7 ? 9u : (g_set.modo == 3 && g_has_vg) ? 6u : (g_set.modo == 4 && g_has_cap) ? 5u : 0u;
  return g_set.modo == 7 ? 9u : g_set.modo == 6 ? 8u : g_set.modo == 5 ? 7u : g_set.modo == 4 ? 5u : g_set.modo == 3 ? 6u : g_set.modo == 2 ? 4u : g_set.modo == 1 ? 1u + (uint32_t)g_set.fluxo : 0u; }
static uint64_t kind_size(uint32_t kind) { return kind ? LP_PIPES[kind - 1]->total : MP_OFF_TOTAL; }
/* espaco que sobra na lista do jogo a cada quadro (os quadros pulados acontecem quando falta) */
static int g_cb_logged;
static void space_report(FILE *f, struct mh_state *s) {
  fprintf(f, "espaco na lista (palavras): minimo=%u pulados=%lu margem=%u pedidos=%u ok=%u\n  por faixa de 1024:", s->sp_min, s->skip_space, s->margin, s->grow_calls, s->grow_ok);
  for (int i = 0; i < 16; i++) fprintf(f, " %u", s->sp_hist[i]);
  fprintf(f, "\n");
  if (s->cb_dumped && !g_cb_logged) {
    g_cb_logged = 1; fprintf(f, "estrutura da lista:");
    for (int i = 0; i < 16; i++) fprintf(f, " %#lx", s->cb_dump[i]);
    fprintf(f, "\n");
  }
}

/* procura na memoria do jogo os descritores (T#) das texturas de vetores de movimento (16_16_FLOAT) e de
 * profundidade (32_FLOAT, arranjo Z) do tamanho de tela; fica com a mais referenciada de cada */
static uint64_t g_dp_good;   /* last depth candidate that showed content in gameplay */
#define DP_KNOWN 0x105e820000ULL   /* a profundidade do jogo dirigindo (mesmo endereco em todas as sessoes; a outra e a do menu) */
struct ext_c { uint64_t base; uint32_t fmt, sw, w, h, n, d[8]; };
/* LSFG-only gameplay test (wait_gameplay_display): the scan stops as soon as one vector texture has 30 references, all
 * that test needs. Loading screens stay far below (2 references in the logs), so they still get a full scan. */
static int g_ext_quick;
static int ext_scan(pid_t pid, FILE *f) {
  int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_VMMAP, pid}; size_t sz = 0;
  if (sysctl(mib, 4, NULL, &sz, NULL, 0)) return 0;
  sz = sz * 4 / 3; char *map = malloc(sz);
  if (!map || sysctl(mib, 4, map, &sz, NULL, 0)) { free(map); return 0; }
  static struct ext_c c[256]; int nc = 0;
  /* GTA VI's UI layer (gk/gk_post.h): 3840x2160 RGBA8, its descriptor's words 1..3 as ps5-mvfg found them
   * (github.com/Swordpdf/ps5-mvfg, dcbprobe.inc); the address differs per console and render profile */
  struct { uint64_t base; uint32_t n, d[8]; } uil[8]; int nu = 0;
  const uint32_t CH = 1 << 20; uint8_t *buf = malloc(CH);
  time_t t0 = time(NULL); uint64_t total = 0; int early = 0;
  for (char *p = map; buf && p < map + sz && !early;) {
    struct kinfo_vmentry *e = (struct kinfo_vmentry *)p;
    if (e->kve_structsize <= 0) break;
    p += e->kve_structsize;
    uint64_t len = e->kve_end - e->kve_start;
    if (!(e->kve_protection & 1) || len > (2ULL << 30) || e->kve_start < 0x1000000000ULL || e->kve_start >= 0x1100000000ULL) continue;
    for (uint64_t off = 0; off < len && !early; off += CH) {
      uint32_t n = len - off < CH ? (uint32_t)(len - off) : CH;
      if (kernel_proc_copyout(pid, e->kve_start + off, buf, n)) break;
      total += n;
      const uint32_t *wv = (const uint32_t *)buf;
      for (uint32_t i = 0; i + 8 <= n / 4; i++) {
        uint32_t w1 = wv[i + 1], w2 = wv[i + 2], w3 = wv[i + 3];
        if ((w3 >> 28) != 9) continue;
        uint32_t fmt = (w1 >> 20) & 0x1ff, sw = (w3 >> 20) & 0x1f;
        int col4k = (fmt == 56 || fmt == 50 || fmt == 36 || fmt == 71) && sw == 27;
        if (!((fmt == 29 && sw == 27) || (fmt == 22 && sw == 24) || col4k)) continue;
        uint32_t w = ((w2 & 0x3fff) << 2 | w1 >> 30) + 1, h = ((w2 >> 14) & 0x3fff) + 1;
        if (w < 1280 || h < 720 || w > 3840 || h > 2160 || (long)w * 9 - (long)h * 16 > (long)w / 8 || (long)h * 16 - (long)w * 9 > (long)w / 8) continue;
        uint64_t base = ((uint64_t)wv[i] << 8) | ((uint64_t)(w1 & 0xff) << 40);
        if ((w1 & ~0xffu) == 0xc3800000u && w2 == 0x021bc3bfu && w3 == 0x91b00facu) {
          int u; for (u = 0; u < nu; u++) if (uil[u].base == base) { uil[u].n++; break; }
          if (u == nu && nu < 8) { uil[nu].base = base; uil[nu].n = 1; for (int q = 0; q < 8; q++) uil[nu].d[q] = wv[i + q]; nu++; }
        }
        int j; for (j = 0; j < nc; j++) if (c[j].base == base && c[j].fmt == fmt) { c[j].n++; break; }
        if (g_ext_quick && j < nc && fmt == 29 && c[j].n >= 30) { early = 1; break; }
        if (j == nc && nc < 256) { c[nc] = (struct ext_c){base, fmt, sw, w, h, 1, {0}}; for (int q = 0; q < 8; q++) c[nc].d[q] = wv[i + q]; nc++; }
      }
    }
    if (time(NULL) - t0 > 60) break;
  }
  free(buf); free(map);
  int best[2] = {-1, -1};
  for (int j = 0; j < nc; j++) {   /* escolha grudada: a textura em uso continua se ainda existir (>= 20 referencias) */
    int e = c[j].fmt == 29 ? 0 : 1;
    if (g_ext_addr[e] && c[j].base == g_ext_addr[e] && c[j].n >= 20) best[e] = -2 - j;
    if (c[j].n >= 3) fprintf(f, "  candidate %s base=%#lx %ux%u sw=%u refs=%u\n", e ? "depth" : "vectors", c[j].base, c[j].w, c[j].h, c[j].sw, c[j].n);
    if (e == 0 && best[0] > -2 && (best[0] < 0 || c[j].n > c[best[0]].n)) best[0] = j;
  }
  if (best[0] <= -2) best[0] = -2 - best[0];
  int stick1 = -1; for (int j = 0; j < nc; j++) if (c[j].fmt == 22 && g_ext_addr[1] && c[j].base == g_ext_addr[1] && c[j].n >= 20) stick1 = j;
  for (int j = 0; j < nc; j++) if (c[j].fmt == 22 && best[0] >= 0 && c[j].w == c[best[0]].w && c[j].h == c[best[0]].h)
    if (best[1] < 0 || c[j].n > c[best[1]].n) best[1] = j;
  if (stick1 >= 0 && best[0] >= 0 && c[stick1].w == c[best[0]].w && c[stick1].h == c[best[0]].h) best[1] = stick1;
  for (int j = 0; j < nc; j++) if (c[j].fmt == 22 && c[j].base == DP_KNOWN && c[j].n >= 3 && best[0] >= 0 && c[j].w == c[best[0]].w && c[j].h == c[best[0]].h) best[1] = j;   /* a conhecida primeiro */
  for (int j = 0; j < nc; j++) if (g_dp_good && c[j].fmt == 22 && c[j].base == g_dp_good && c[j].n >= 3 && best[0] >= 0 && c[j].w == c[best[0]].w && c[j].h == c[best[0]].h) best[1] = j;
  int alt = -1;   /* a outra candidata (a GPU conta o conteudo das duas; o injetor fica com a que tem) */
  for (int j = 0; j < nc; j++) if (c[j].fmt == 22 && best[1] >= 0 && j != best[1] && c[j].base != c[best[1]].base && c[j].n >= 20 && c[j].w == c[best[1]].w && c[j].h == c[best[1]].h)
    if (alt < 0 || c[j].n > c[alt].n) alt = j;
  g_ext_cnt[0] = best[0] >= 0 ? c[best[0]].n : 0; g_ext_cnt[1] = best[1] >= 0 ? c[best[1]].n : 0;
  /* candidatas a cena sem HUD: texturas de cor 4K (fora os buffers de tela), as 4 mais referenciadas */
  for (int e = 2; e < 6; e++) g_ext_addr[e] = 0;
  for (int e = 2; e < 6; e++) {
    int bj = -1;
    for (int j = 0; j < nc; j++) {
      if (!(c[j].fmt == 56 || (e > 2 && (c[j].fmt == 50 || c[j].fmt == 36 || c[j].fmt == 71))) || c[j].w != 3840 || c[j].h != 2160) continue;   /* a 1a (camada do HUD) e RGBA8 */
      if (c[j].base == g_game[0] || c[j].base == g_game[1] || c[j].base == g_gen) continue;
      int used = 0; for (int q = 2; q < e; q++) if (g_ext_addr[q] == c[j].base) used = 1;
      if (!used && (bj < 0 || c[j].n > c[bj].n)) bj = j;
    }
    if (bj < 0) break;
    g_ext_addr[e] = c[bj].base; g_ext_w[e] = c[bj].w; g_ext_h[e] = c[bj].h; g_ext_sw[e] = c[bj].sw; g_ext_fmt[e] = c[bj].fmt; g_ext_n[e] = c[bj].n;
    for (int q = 0; q < 8; q++) g_ext_desc[e][q] = c[bj].d[q];
    fprintf(f, "  HUD-free scene? candidate %d: %#lx format %u refs %u\n", e - 2, c[bj].base, c[bj].fmt, c[bj].n);
  }
  {
    int bu = -1; for (int u = 0; u < nu; u++) if (bu < 0 || uil[u].n > uil[bu].n) bu = u;
    if (bu >= 0) {   /* kept when a later search misses it: the layer stays for the session */
      g_ext_addr[7] = uil[bu].base; g_ext_w[7] = 3840; g_ext_h[7] = 2160; g_ext_sw[7] = 27; g_ext_fmt[7] = 56; g_ext_n[7] = uil[bu].n;
      for (int q = 0; q < 8; q++) g_ext_desc[7][q] = uil[bu].d[q];
      fprintf(f, "  UI layer: %#lx refs %u (%d address%s with its signature)\n", uil[bu].base, uil[bu].n, nu, nu == 1 ? "" : "es");
    } else if (!g_ext_addr[7]) {
      fprintf(f, "  UI layer: not found; 4K RGBA8 descriptors seen:");
      int shown = 0;
      for (int j = 0; j < nc && shown < 4; j++) if (c[j].fmt == 56 && c[j].w == 3840 && c[j].h == 2160) {
        fprintf(f, " [%#lx refs %u:", c[j].base, c[j].n); for (int q = 1; q < 4; q++) fprintf(f, " %08x", c[j].d[q]); fprintf(f, "]"); shown++; }
      fprintf(f, "\n");
    }
  }
  fprintf(f, "scan: %.0f MiB in %ld s%s\n", total / 1048576.0, (long)(time(NULL) - t0),
          early ? " (stopped early: vector texture at 30 references)" : "");
  for (int e = 0; e < 2; e++) if (best[e] >= 0) {
    g_ext_addr[e] = c[best[e]].base; g_ext_w[e] = c[best[e]].w; g_ext_h[e] = c[best[e]].h; g_ext_sw[e] = c[best[e]].sw;
    for (int q = 0; q < 8; q++) g_ext_desc[e][q] = c[best[e]].d[q];
    fprintf(f, "  descriptor:"); for (int q = 0; q < 8; q++) fprintf(f, " %08x", g_ext_desc[e][q]); fprintf(f, "\n");
    fprintf(f, "chosen %s: %#lx %ux%u\n", e ? "depth" : "vectors", g_ext_addr[e], g_ext_w[e], g_ext_h[e]);
  }
  g_ext_addr[6] = 0;
  if (alt >= 0) { g_ext_addr[6] = c[alt].base; g_ext_w[6] = c[alt].w; g_ext_h[6] = c[alt].h; g_ext_sw[6] = c[alt].sw; for (int q = 0; q < 8; q++) g_ext_desc[6][q] = c[alt].d[q];
                  fprintf(f, "  other depth candidate: %#lx\n", g_ext_addr[6]); }
  return best[0] >= 0 || best[1] >= 0;
}
#ifdef GK_HDR_AUTO
/* MihawkGen does not consume game vectors, so upstream's vector-mode loading
 * hold never runs here. Reuse its gameplay readiness test before selecting an
 * HDR/SDR pipeline. The splash screen can change the registered format several
 * times even when HDMI itself stays in HDR mode. */
struct display_id {
  uint64_t buf0, buf1;
  uint32_t registrations, readded, memory_type, registered_fmt;
  uint8_t fmt;
};
static int display_id_read(pid_t pid, struct display_id *id) {
  uint32_t cave[15] = {0}, reset = 0;
  if (kernel_proc_copyout(pid, MH_CAVE_STATE, cave, sizeof cave) ||
      kernel_proc_copyout(pid, BASE + 0xE3BDD40u, &reset, sizeof reset) ||
      kernel_proc_copyout(pid, MH_FMT_ADDR, &id->fmt, sizeof id->fmt) ||
      kernel_proc_copyout(pid, BASE + 0xE3BEE20u, &id->buf0, sizeof id->buf0) ||
      kernel_proc_copyout(pid, BASE + 0xE3BEE40u, &id->buf1, sizeof id->buf1)) return 0;
  id->registrations = cave[12]; id->readded = cave[13];
  id->memory_type = cave[14]; id->registered_fmt = cave[11];
  return cave[0] == 2 && cave[1] == 2 && cave[8] == 2 &&
         (id->fmt == 24 || id->fmt == 28) && id->registered_fmt == id->fmt &&
         id->registrations == id->readded && !reset && id->buf0 && id->buf1 &&
         (id->fmt != 24 || id->memory_type == 12);
}
static int display_id_equal(const struct display_id *a, const struct display_id *b) {
  return a->buf0 == b->buf0 && a->buf1 == b->buf1 &&
         a->registrations == b->registrations && a->readded == b->readded &&
         a->memory_type == b->memory_type && a->registered_fmt == b->registered_fmt &&
         a->fmt == b->fmt;
}
/* Gameplay test. LPZ's loading-screen criterion counts references to the game's motion-vector and depth textures.
 * The LSFG-only build never reads either texture (the pack is refused when it needs them), and the depth pick can stay
 * on a rarely used candidate for several scans after gameplay has begun (about 45 s in one test). There the vectors
 * alone decide; the display must still hold steady for 8 s. */
static int gameplay_ready(void) {
#ifdef GK_LSFG_ONLY
  return g_ext_addr[0] && g_ext_cnt[0] >= 30;
#else
  return ext_ready();
#endif
}
static int wait_gameplay_display(pid_t pid, FILE *f) {
  time_t t0 = time(NULL), deadline = t0 + 300;
#ifdef GK_LSFG_ONLY
  g_ext_quick = 1;
#endif
  notify("gk-lpz: waiting for gameplay frames and display mode");
  while (time(NULL) < deadline && find_game() == pid) {
    /* These reference counts are LPZ's existing loading-screen criterion. A
     * fixed delay alone can expire during the game's HDR splash transitions. */
    if (!ext_scan(pid, f) || !gameplay_ready()) {
      fprintf(f, "gameplay wait (+%lds): vectors=%u depth=%u; waiting\n", (long)(time(NULL) - t0), g_ext_cnt[0], g_ext_cnt[1]);
      sleep(5); continue;
    }
    struct display_id first = {0}, now = {0};
    int stable = 1;
    for (int i = 0; i < 32; i++) {
      if (find_game() != pid || !display_id_read(pid, &now)) { stable = 0; break; }
      if (i == 0) first = now;
      else if (!display_id_equal(&first, &now)) { stable = 0; break; }
      usleep(250000);
    }
#ifdef GK_LSFG_ONLY
    /* the vectors were ready just before the 8 s window, and nothing reads them: the steady display is the check */
    const int again = 1;
#else
    const int again = ext_scan(pid, f) && gameplay_ready();
#endif
    if (stable && again && display_id_read(pid, &now) && display_id_equal(&first, &now)) {
      g_ext_quick = 0;
      fprintf(f, "gameplay display settled (+%lds): fmt=%u memory_type=%u registrations=%u vectors=%u depth=%u\n",
              (long)(time(NULL) - t0), now.fmt, now.memory_type, now.registrations, g_ext_cnt[0], g_ext_cnt[1]);
      return 1;
    }
    fprintf(f, "gameplay display changed or vectors not ready (+%lds); retrying\n", (long)(time(NULL) - t0));
    sleep(2);
  }
  g_ext_quick = 0;
  fprintf(f, "gameplay display did not settle within startup window; frame generation left off\n");
  return 0;
}
#endif
/* refaz as tabelas de descritores e as listas (depois de achar as texturas do jogo) */
static int lsfg_rebuild(pid_t pid, FILE *f, struct mh_state *s) {
  uint64_t tbl_bytes = 2ULL * LP_NVAR * g_lp->npasses * (uint64_t)g_lp->table_sz;
  uint8_t *tables = calloc(1, tbl_bytes), *streams = calloc(1, 8 * MH_STREAM_SLOT);
  if (!tables || !streams) { free(tables); free(streams); return 0; }
  for (int k = 0; k < 2; k++) for (int h = 0; h < LP_NVAR; h++) for (uint32_t p = 0; p < g_lp->npasses; p++)
    lp_build_table((uint32_t *)(tables + ((uint64_t)(k * LP_NVAR + h) * g_lp->npasses + p) * (uint64_t)g_lp->table_sz), &g_lp->passes[p], k);
  int ok = upload(pid, g_va + g_lp->off_tables, tables, tbl_bytes, f, "tabelas") == 0;
#ifdef GK_MENU
  int dyn = g_gk_ko >= 0;                               /* the status bar's passes come and go with its switch */
#ifdef GK_SHARP
  dyn |= g_sh_k0 >= 0;                                  /* so do the sharpening's */
#endif
#else
  const int dyn = 0;
#endif
  if (ok && (g_lp->need_ext || g_lp->cf || dyn)) {      /* o tamanho da textura do jogo vai nas listas (push) */
    for (int k = 0; k < 2; k++) {
      uint32_t ovn;
      for (int h = 0; h < LP_NVAR; h++) { int slot = k * LP_NVAR + h;
        s->slot_words[slot] = lp_build_stream((uint32_t *)(streams + slot * MH_STREAM_SLOT), k, h, 0, s->slot_ov[slot], &ovn, s->slot_cap[slot]); }
      s->slot_words[6 + k] = lp_build_stream((uint32_t *)(streams + (6 + k) * MH_STREAM_SLOT), k, 0, 1, s->slot_ov[6 + k], &ovn, s->slot_cap[6 + k]);
    }
    ok = upload(pid, g_va + g_lp->off_stream, streams, 8 * MH_STREAM_SLOT, f, "listas") == 0;
    if (ok && s->pipe_kind == 9) lp_dbl_setup(pid, f, s);
    if (ok) pipe_publish(pid, s);
  }
  free(tables); free(streams);
  return ok;
}
/* captura (diagnostico): no proximo quadro a secao de captura roda; depois copia os 3 recortes para arquivos */
static int g_cap_n;
static int cap_once(pid_t pid, FILE *f, struct mh_state *s, const char *pre, int quiet) {
  if (s->pipe_kind < 1 || s->pipe_kind > LP_NPIPES || !LP_PIPES[s->pipe_kind - 1]->cap_img[0]) {
    fprintf(f, "capture: only in the capture modes\n"); notify("LPZ Framegen: capture needs a Guard mode"); return 0;
  }
  const struct lp_pipe *lp = LP_PIPES[s->pipe_kind - 1];
  if (!g_ext_addr[0] && !g_ext_addr[1]) {
    notify("LPZ Framegen: looking for game motion vectors...");
    if (ext_scan(pid, f)) lsfg_rebuild(pid, f, s);
  }
  uint32_t before = s->cap_done, one = 1, now = before;
  kernel_proc_copyin(pid, &one, MH_STATE_ADDR + __builtin_offsetof(struct mh_state, cap_req), 4);
  for (int i = 0; i < 60 && now == before; i++) { usleep(50000); kernel_proc_copyout(pid, MH_STATE_ADDR + __builtin_offsetof(struct mh_state, cap_done), &now, 4); }
  if (now == before) { fprintf(f, "capture: the frame did not run\n"); return 0; }
  usleep(quiet ? 60000 : 200000);
  static const char *nome0[8] = {"anterior", "atual", "gerado", "vetores", "profundidade", "x", "x", "x"};
  static const char *nome2[8] = {"anterior", "atual", "gerado", "cand0", "cand1", "cand2", "cand3", "x"};
  static const char *nome3[8] = {"anterior", "atual", "gerado", "gerado_zoom", "profundidade", "vetores", "x", "x"};
  static const char *nome1[8] = {"anterior", "atual", "vetores", "profundidade", "prof_anterior", "x", "x", "x"};
  const char *const *nome = lp == &LPCAP ? nome1 : (lp == &LG50 || lp == &MG || lp == &MGV) ? nome3 : (lp == &VGP || lp == &LH50) ? nome2 : nome0;
  uint8_t *b = malloc(2304 * 1296 * 4); if (!b) return 0;
  for (int j = 0; j < 8; j++) {
    if (!lp->cap_img[j]) continue;
    uint64_t a = s->va + lp->off_images + lp->images[lp->cap_img[j]].off;
    uint32_t cw = lp->images[lp->cap_img[j]].w, ch = lp->images[lp->cap_img[j]].h; size_t len = (size_t)cw * ch * 4;
    char path[96]; snprintf(path, sizeof path, "%s%s.rgba", pre, nome[j]);
    int rc = kernel_proc_copyout(pid, a, b, len);
    FILE *o = rc ? NULL : fopen(path, "wb"); if (o) { fwrite(b, 1, len, o); fclose(o); }
    if (!quiet || rc) fprintf(f, "captura: %s %ux%u rc=%d\n", path, cw, ch, rc);
  }
  free(b);
  return 1;
}
static void capture(pid_t pid, FILE *f, struct mh_state *s) {
  char pre[64]; snprintf(pre, sizeof pre, "/data/lpz/cap%d_", ++g_cap_n);
  if (cap_once(pid, f, s, pre, 0)) notify("LPZ Framegen: frames captured");
}
/* gravacao (diagnostico): 60 capturas, uma por segundo, em /data/lpz/rec/NN_*.rgba */
static void record(pid_t pid, FILE *f, struct mh_state *s) {
  mkdir("/data/lpz/rec", 0777);
  notify("LPZ Framegen: recording 60 s");
  fprintf(f, "gravacao: comeco\n");
  struct timespec t0, tn; clock_gettime(CLOCK_MONOTONIC, &t0);
  int ok = 0;
  for (int i = 0; i < 60; i++) {
    char pre[64]; snprintf(pre, sizeof pre, "/data/lpz/rec/%02d_", i);
    ok += cap_once(pid, f, s, pre, 1);
    for (;;) { clock_gettime(CLOCK_MONOTONIC, &tn); if ((tn.tv_sec - t0.tv_sec) * 1000 + (tn.tv_nsec - t0.tv_nsec) / 1000000 >= (i + 1) * 1000) break; usleep(20000); }
  }
  fprintf(f, "gravacao: %d de 60 capturas\n", ok);
  notify("LPZ Framegen: recording finished");
}
/* tempo na GPU da nossa lista (relogio da GPU gravado no comeco, antes da montagem e no fim) */
static uint64_t g_ts_last0, g_ts_n, g_ts_sum, g_ts_max, g_ts_cmp_sum, g_ts_per_sum, g_ts_per_n, g_ts_cf_sum, g_ts_cf_n;
/* GPU profile (lsfg_build.h GK_PROF_FLAG): per pass j the summed time since the stamp before it, over g_prof_cnt frames */
static uint64_t g_prof_sum[GK_PROF_MAX], g_prof_cnt, g_prof_bad;
static void gpu_prof_sample(pid_t pid, struct mh_state *s) {
  enum { HEAD = (GK_PROF_OFF - 0x200) / 8 };              /* the gpu_ts words from 0x200, then the per-pass stamps */
  static uint64_t b[HEAD + GK_PROF_MAX];
  const uint32_t n = g_prof_n;
  if (!n || n > GK_PROF_MAX) return;
  if (kernel_proc_copyout(pid, s->va + g_lp->off_mark + 0x200, b, (HEAD + n) * 8)) return;
  const uint64_t t0 = b[0], t1 = b[2], *t = b + HEAD;    /* start and end of the list (gpu_ts 0x200, 0x210) */
  static uint64_t last_t0;
  if (!t0 || t0 == last_t0 || t1 <= t0 || t1 - t0 > 100000000ULL) return;   /* the same frame as last time: skip */
  uint64_t prev = t0;
  for (uint32_t j = 0; j < n; j++) {                     /* one whole frame: every stamp in order inside its list */
    if (t[j] < prev || t[j] > t1) { g_prof_bad++; return; }
    prev = t[j];
  }
  prev = t0;
  for (uint32_t j = 0; j < n; j++) { g_prof_sum[j] += t[j] - prev; prev = t[j]; }
  g_prof_cnt++; last_t0 = t0;
}
static void gpu_prof_report(FILE *f) {
  if (!g_prof_cnt) {
    if (g_prof_bad) fprintf(f, "GPU profile: no whole frame read (%lu torn)\n", g_prof_bad);
    g_prof_bad = 0; return;
  }
  const double ms = 1.0 / ((double)g_prof_cnt * 100000.0);    /* 100 MHz clock (gpu_time_report) */
  enum { G_NET, G_GEN, G_BOX, G_CF, G_SH, G_PO, G_BAR, G_MENU, G_OTHER, G_N };
  static const char *const NAME[G_N] = {"LSFG motion network", "LSFG generate", "box copies", "character fix", "sharpening and colour",
                                        "UI mask and scene cuts", "status bar", "menu", "other"};
  double grp[G_N] = {0}, tot = 0;
  int gen = -1;                                           /* the first pass that writes the generated frame */
  for (uint32_t i = 0; i < g_lp->npasses && gen < 0; i++) {
    const struct lp_pass *p = &g_lp->passes[i];
    for (int j = 0; j < p->nbind; j++) if (p->type[j] == 'I' && p->ref[j] == -3) gen = (int)i;
  }
  for (uint32_t j = 0; j < g_prof_n; j++) {
    const uint32_t i = g_prof_pass[j]; const struct lp_pass *p = &g_lp->passes[i];
    int g = G_OTHER;
    if (g_lp->kernels[p->k].npush == 6 && p->nbind == 2) g = G_BOX;
#ifdef GK_CHARFIX
    else if (gk_cf_is_pass(p)) g = G_CF;
#endif
#ifdef GK_SHARP
    else if (gk_sh_is_pass(p)) g = G_SH;
#endif
#ifdef GK_POST
    else if (gk_po_is_pass(p)) g = G_PO;
#endif
#ifdef GK_MENU
    else if (g_gk_ko >= 0 && p->k == (uint32_t)g_gk_ko) g = G_BAR;
    else if (g_gk_km >= 0 && p->k == (uint32_t)g_gk_km) g = G_MENU;
#endif
    else if (gen >= 0 && (int)i < gen) g = G_NET;
    else if ((int)i == gen) g = G_GEN;
    grp[g] += g_prof_sum[j] * ms; tot += g_prof_sum[j] * ms;
  }
  fprintf(f, "GPU profile (%lu frames, %u passes, %.2f ms):", g_prof_cnt, g_prof_n, tot);
  for (int g = 0; g < G_N; g++) if (grp[g] > 0) fprintf(f, "  %s %.3f", NAME[g], grp[g]);
  fprintf(f, "\n");
  enum { TOP = 12 };
  uint32_t top[TOP]; int nt = 0;                          /* the slowest passes, slowest first */
  for (uint32_t j = 0; j < g_prof_n; j++) {
    int at;
    if (nt < TOP) at = nt++;
    else if (g_prof_sum[j] > g_prof_sum[top[TOP - 1]]) at = TOP - 1;
    else continue;
    while (at > 0 && g_prof_sum[top[at - 1]] < g_prof_sum[j]) { top[at] = top[at - 1]; at--; }
    top[at] = j;
  }
  for (int r = 0; r < nt; r++) {
    const uint32_t j = top[r], i = g_prof_pass[j]; const struct lp_pass *p = &g_lp->passes[i];
    fprintf(f, "  #%u pass %u kernel %u groups %ux%u: %.3f ms\n", j, i, (unsigned)p->k, (unsigned)p->gx, (unsigned)p->gy, g_prof_sum[j] * ms);
  }
  memset(g_prof_sum, 0, sizeof g_prof_sum); g_prof_cnt = g_prof_bad = 0;
}
static void gpu_time_sample(pid_t pid, struct mh_state *s) {
  if (g_prof_on) gpu_prof_sample(pid, s);
  uint64_t v[4]; if (kernel_proc_copyout(pid, s->va + g_lp->off_mark + 0x200, v, sizeof v)) return;   /* v[3]: end of the character fix */
  if (!v[0] || v[0] == g_ts_last0 || v[2] < v[0] || v[2] - v[0] > 100000000ULL) return;
  if (g_ts_last0 && v[0] > g_ts_last0 && v[0] - g_ts_last0 < 10000000ULL) { g_ts_per_sum += v[0] - g_ts_last0; g_ts_per_n++; }
  g_ts_last0 = v[0];
  uint64_t d = v[2] - v[0]; g_ts_n++; g_ts_sum += d; if (d > g_ts_max) g_ts_max = d;
  if (v[1] > v[0] && v[1] < v[2]) g_ts_cmp_sum += v[2] - v[1];
  if (v[1] > v[0] && v[3] > v[1] && v[3] <= v[2]) { g_ts_cf_sum += v[3] - v[1]; g_ts_cf_n++; }
}
static void gpu_time_report(FILE *f) {
  if (g_prof_on) gpu_prof_report(f);
  if (!g_ts_n) return;
  /* relogio: assume 100 MHz; confere pelo intervalo entre quadros (deveria dar ~33,3 ms) */
  double per = g_ts_per_n ? (double)g_ts_per_sum / g_ts_per_n / 100000.0 : 0;
  fprintf(f, "GPU, our list: average %.2f ms, max %.2f ms, vector part (+counter) %.2f ms (%lu frames; frame interval %.1f ms at 100 MHz)\n",
          g_ts_sum / (double)g_ts_n / 100000.0, g_ts_max / 100000.0, g_ts_cmp_sum / (double)g_ts_n / 100000.0, g_ts_n, per);
  if (g_ts_cf_n) fprintf(f, "GPU, character fix passes: average %.2f ms (%lu frames)\n", g_ts_cf_sum / (double)g_ts_cf_n / 100000.0, g_ts_cf_n);
  g_ts_cf_sum = g_ts_cf_n = 0;
  g_ts_n = g_ts_sum = g_ts_max = g_ts_cmp_sum = g_ts_per_sum = g_ts_per_n = 0;
}
/* troca de modo com o jogo rodando: a rotina no jogo desmonta (libera a memoria), depois aloca o tamanho do outro modo */
#ifndef LPZ_HEADLESS
static int pipe_switch(pid_t pid, FILE *f, struct mh_state *s, uint32_t kind) {
#define SETF(field, val) do { __typeof__(s->field) _v = (val); kernel_proc_copyin(pid, &_v, MH_STATE_ADDR + __builtin_offsetof(struct mh_state, field), sizeof _v); } while (0)
  fprintf(f, "troca de modo -> %s %d%%\n", kind ? "LSFG" : "MihawkGen", kind ? LP_PIPES[kind - 1]->flow_pct : 0);
  SETF(req_stop, 1);
  int i;
  for (i = 0; i < 60; i++) { usleep(100000); kernel_proc_copyout(pid, MH_STATE_ADDR, s, sizeof *s); if (s->stage == 9 || s->stage < 0) break; }
  if (s->stage != 9) { fprintf(f, "  desmontagem: stage=%d\n", s->stage); return 0; }
  SETF(pipe_kind, kind); SETF(size, kind_size(kind));
  SETF(after_stop, 0); SETF(rate_mode, 0); SETF(hist, 0u);
  SETF(stage, 0); SETF(req_stop, 0);
  for (i = 0; i < 60; i++) { usleep(100000); kernel_proc_copyout(pid, MH_STATE_ADDR, s, sizeof *s); if (s->stage == 3 || s->stage < 0) break; }
  fprintf(f, "  allocation: stage=%d rc_alloc=%#x va=%#lx stg=%#lx\n", s->stage, s->rc_alloc, s->va, s->stg);
  if (s->stage != 3 || !s->stg) return 0;
  g_stg = s->stg;
  int ok = pipe_upload(pid, f, s);
  fprintf(f, "  troca ok=%d\n", ok);
  return ok;
#undef SETF
}
#endif
int main(void) {
  mkdir("/data/lpz", 0777); mkdir("/data/lpz/mh", 0777);
  /* another LPZ already hooked this game (a second launcher still alive): leave everything as it is - its log, the crash
   * marker and the settings belong to the running one (p16+p17: the duplicate read the marker as a crash) */
  { pid_t gp = find_game(); uint8_t hk[5];
    if (gp > 0 && !kernel_proc_copyout(gp, HOOK, hk, 5) && memcmp(hk, ORIG, 5)) { notify("LPZ Framegen: already running - restart the console fully to load another version"); return 1; } }
  FILE *f = fopen("/data/lpz/mihawk.txt", "w"); if (!f) return 1;
  setvbuf(f, NULL, _IONBF, 0);
#ifdef GK_LSFG_ONLY
  char pack_status[512];
  if (!lp_pack_load("/data/lpz/lossless.pack", pack_status, sizeof pack_status)) {
    fprintf(f, "LSFG private pack rejected: %s\n", pack_status);
    fclose(f); notify("gk-lzp-lsfg: missing or invalid lossless.pack"); return 1;
  }
  g_has_lsfg = 1; g_cf_avail = LG50.cf;
#ifdef GK_SHARP
  g_sh_avail = g_sh_k0 >= 0;
#ifdef GK_POST
  g_po_avail = g_po_k0 >= 0 ? (int)(g_po_en & 3u) : 0;
#endif
#endif
  fprintf(f, "LSFG private pack: %s; no Guard\n", pack_status);
#endif
  #ifndef LPZ_HEADLESS
  settings_load();
  #else
  #ifdef LPZ_NO_GUARD
#ifdef GK_LSFG_ONLY
  g_set.modo = 6;
  g_set.preset = PRESET_CUSTOM;
  fprintf(f, "LPZ headless: LSFG without Guard, 50%%, Performance graphics, sharpness 4\n");
#else
  g_set.modo = 0;  /* MihawkGen alone: isolate Guard's live motion/depth reads. */
  g_set.preset = PRESET_CUSTOM;
  fprintf(f, "LPZ headless: MihawkGen without Guard, 50%%, Performance graphics, sharpness 4\n");
#endif
  #else
  fprintf(f, "LPZ-only headless: default MihawkGen + Guard, 50%%, Performance graphics, sharpness 4\n");
  #endif
  g_modo_saved = g_set.modo; g_fluxo_saved = g_set.fluxo;
  #endif
#ifdef GK_MENU
  gk_settings_load(f);   /* frame gen on/off, FPS counter; the menu shortcuts */
  gk_menu_init(f);       /* game patch switches and boot3's XML list */
#endif
  if (!access(MODE_GUARD, F_OK)) {                     /* a ultima montagem de modo nao chegou aos 15 s: caiu */
    FILE *gm = fopen(MODE_GUARD, "r"); int bad = -1; if (gm) { if (fscanf(gm, "%d", &bad) != 1) bad = -1; fclose(gm); }
    remove(MODE_GUARD);
    /* volta para o padrao testado (MihawkGen + Guard, preset Balanced); se foi ele que caiu, MihawkGen sem Guard */
    if (bad == 9) { g_set.modo = 0; g_set.preset = PRESET_CUSTOM; } else if (bad == 10) { g_set.modo = 7; g_set.preset = PRESET_CUSTOM; } else { g_set.modo = 7; g_set.preset = 1; }   /* 10 crashed: plain Balanced, kept by "Custom" (the preset may mean mode 8) */
    g_set.fluxo = 0; g_modo_saved = g_set.modo; g_fluxo_saved = 0;
    #ifndef LPZ_HEADLESS
    settings_save();
    #endif
    g_guard_msg = bad;
#ifdef GK_HDR_AUTO
#ifdef GK_LSFG_ONLY
    notify("gk-lzp-lsfg: previous game session ended during setup; retry after a cold boot");
#else
    notify("gk-lpz: previous game session ended during setup; using MihawkGen without Guard");
#endif
#else
    notify(g_set.modo == 7 ? "LPZ Framegen: the last mode crashed the game - switched back to Balanced (MihawkGen + Guard)"
                           : "LPZ Framegen: MihawkGen + Guard crashed the game - switched to MihawkGen (no Guard)");
#endif
  }
#ifdef GK_HDR_AUTO
  /* Keep the selected headless generator on both settled display formats,
   * including after an old mode crash marker. */
#ifdef GK_LSFG_ONLY
  g_set.modo = 6; g_set.preset = PRESET_CUSTOM; g_modo_saved = 6;
#else
  g_set.modo = 0; g_set.preset = PRESET_CUSTOM; g_modo_saved = 0;
#endif
#endif
#ifdef BLIND_AB
  /* blind A/B (dev builds): each game session runs Balanced (A) or Game vectors (B) at random; only this log says which.
   * Not saved to the config; teste_cego=0 turns it off; skipped after a crash (the guard above already chose the mode) */
  /* with WITH_MGV the pair is Balanced vs Balanced with Guard "vectors first"; otherwise Balanced vs Game vectors */
  int blind_b = g_has_mgv ? 8 : 3;
  if (g_blind_on && g_guard_msg == -2 && (g_has_mgv || g_has_vg) && (g_set.modo == 7 || g_set.modo == blind_b)) {
    struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts);
    uint32_t r = (uint32_t)ts.tv_nsec ^ (uint32_t)(ts.tv_nsec >> 13) ^ (uint32_t)ts.tv_sec; r ^= r >> 7; r ^= r >> 3;
    g_blind = 1; g_set.modo = (r & 1) ? blind_b : 7;
    fprintf(f, "blind test: this session = %s\n", g_set.modo == 8 ? "B (Balanced, Guard vectors first)" : g_set.modo == 3 ? "B (Game vectors)" : "A (Balanced)");
  }
#endif
  pid_t pid = find_game();
#ifdef GK_LSFG_ONLY
#ifdef GK_BRAND
  fprintf(f, GK_BRAND " " LPZ_VERSION " mode=%d pid=%d passes=%u kernels=%u total=%#llx\n",
#else
  fprintf(f, "gk-lzp-lsfg " LPZ_VERSION " mode=%d pid=%d passes=%u kernels=%u total=%#llx\n",
#endif
          MODE, pid, LG50.npasses, LG50.nkernels, (unsigned long long)LG50.total);
#else
  fprintf(f, "lpz framegen mihawk " LPZ_VERSION " modo=%d pid=%d passes=%d kernels=%d total=%#llx\n", MODE, pid, MP_NPASSES, MP_NKERNELS, MP_OFF_TOTAL);
#endif
  if (pid < 0) { fclose(f); notify("LPZ Framegen: open GTA VI first"); return 1; }
  uint8_t cur[5]; kernel_proc_copyout(pid, HOOK, cur, 5);
  if (memcmp(cur, ORIG, 5)) { fprintf(f, "hook already in use\n"); fclose(f); notify("LPZ Framegen: hook already in use"); return 1; }
  struct mh_state s; memset(&s, 0, sizeof s);
#ifdef GK_DRS40
  s.drs_scale_bits = drs40_scale_bits(GK_DRS_START_PCT);
#endif
  s.fn_dmsize  = sym(pid, "libkernel.sprx", "sceKernelGetDirectMemorySize");
  s.fn_alloc   = sym(pid, "libkernel.sprx", "sceKernelAllocateDirectMemory");
  s.fn_map     = sym(pid, "libkernel.sprx", "sceKernelMapDirectMemory");
  s.fn_munmap  = sym(pid, "libkernel.sprx", "sceKernelMunmap");
  s.fn_release = sym(pid, "libkernel.sprx", "sceKernelReleaseDirectMemory");
  s.fn_submit  = sym(pid, "libSceAgcDriver.sprx", "sceAgcDriverSubmitDcb");
  s.fn_setflip = kernel_proc_getlong(pid, BASE + 0xa3eb6c0);
  s.pipe_kind = want_kind(); s.size = kind_size(s.pipe_kind); s.mode = MODE;
  /* lista por ponteiro: se a ultima sessao com ela caiu (marcador ainda existe), desliga */
  if (g_ib && !access("/data/lpz/ib_em_teste", F_OK)) { g_ib = 0; settings_save(); fprintf(f, "lista por ponteiro: sessao anterior caiu, desligada\n"); }
  if (g_ib) { FILE *m = fopen("/data/lpz/ib_em_teste", "w"); if (m) fclose(m); } else remove("/data/lpz/ib_em_teste");
  s.use_ib = g_ib; s.margin = 128; s.use_grow = 1;
  fprintf(f, "lista por ponteiro (IB)=%d\n", g_ib);
  s.fn_mmap = sym(pid, "libkernel.sprx", "mmap");
  s.fn_wait = sym(pid, "libSceAgcDriver.sprx", "sceAgcDriverWaitUntilSafeForRendering");
  s.fn_fliprate = MODE == 2 ? sym(pid, "libSceVideoOut.sprx", "sceVideoOutSetFlipRate") : 0;
  s.fn_flipstatus = sym(pid, "libSceVideoOut.sprx", "sceVideoOutGetFlipStatus");
  s.fn_usleep = sym(pid, "libkernel.sprx", "sceKernelUsleep");
#ifdef GK_CLOSE_DRAIN
  s.fn_unregister = sym(pid, "libSceVideoOut.sprx", "sceVideoOutUnregisterBuffers");
  s.fn_flip_pending = sym(pid, "libSceVideoOut.sprx", "sceVideoOutIsFlipPending");
  /* The exact-title import slot must still point at Sony's implementation.
   * Do not overwrite an unknown patch or an unresolved lazy-binding stub. */
  uint64_t unreg_got = kernel_proc_getlong(pid, MH_UNREG_GOT);
  if (!s.fn_unregister || !s.fn_flip_pending || !s.fn_usleep ||
      unreg_got != s.fn_unregister) {
    fprintf(f, "close drain unavailable: unregister=%#lx pending=%#lx usleep=%#lx got=%#lx; refusing GPU injection\n",
            s.fn_unregister, s.fn_flip_pending, s.fn_usleep, unreg_got);
    fclose(f); return 1;
  }
#endif
  s.fila_max = g_set.fila; s.fg_on = g_set.fg;
#ifdef GK_MENU
  s.pace_ticks = gk_pace_ticks();
#endif
  s.mask_c1 = COMBOS[g_set.c_menu].mask; s.mask_c2 = COMBOS[g_set.c_fg].mask;
  for (int i = 0; i < 2; i++) g_game[i] = kernel_proc_getlong(pid, BASE + 0xE3BEE20 + i * 32);
  uint32_t gst[15];
  if (kernel_proc_copyout(pid, MH_CAVE_STATE, gst, sizeof gst)) {
    fprintf(f, "third-buffer record could not be read; refusing frame generation\n"); fclose(f); return 1;
  }
  g_gen = *(uint64_t *)&gst[2]; s.gen_idx = (int32_t)gst[1];
#ifdef GK_HDR_AUTO
  if (gst[0] != 2 || !g_gen || !wait_gameplay_display(pid, f)) {
    fprintf(f, "third buffer or gameplay display not ready; frame generation left off\n");
    fclose(f); return 1;
  }
  /* The splash may have replaced the registration while the gate waited.
   * Capture only the final game buffers and third-buffer state. */
  for (int i = 0; i < 2; i++) g_game[i] = kernel_proc_getlong(pid, BASE + 0xE3BEE20 + i * 32);
  if (kernel_proc_copyout(pid, MH_CAVE_STATE, gst, sizeof gst)) {
    fprintf(f, "third-buffer record changed while gameplay gate finished\n"); fclose(f); return 1;
  }
  g_gen = *(uint64_t *)&gst[2]; s.gen_idx = (int32_t)gst[1];
#endif
  s.display_buf0 = g_game[0]; s.display_buf1 = g_game[1]; s.display_reg_count = gst[12];
  fprintf(f, "3rd buffer: state=%u index=%u va=%#lx; our buffers=%u (4th: index %u, va %#lx)\n", gst[0], gst[1], g_gen,
          gst[9], gst[9] == 2 ? gst[1] + 1 : 0, gst[9] == 2 ? g_gen + 0x2000000 : 0);
  fprintf(f, "3rd buffer: extra registrations=%u re-added=%u type=%u registered format=%u\n",
          gst[12], gst[13], gst[14], gst[11]);
  if (gst[0] != 2 || !g_gen) { fclose(f); notify("LPZ Framegen: start the game with lpz_boot3 loaded"); return 1; }
#ifdef GK_HDR_AUTO
  /* Startup can re-register the buffers while HDR mode settles. Only use the
   * most recent registration, and never use a type-11 buffer for HDR output. */
  { uint8_t fmt = 0; uint32_t reset = 0;
    if (kernel_proc_copyout(pid, MH_FMT_ADDR, &fmt, sizeof fmt) ||
        kernel_proc_copyout(pid, BASE + 0xE3BDD40u, &reset, sizeof reset) ||
        (fmt != 24 && fmt != 28) || reset || gst[11] != fmt ||
        gst[12] != gst[13] || gst[1] != 2 || gst[8] != 2 ||
        (fmt == 24 && gst[14] != 12)) {
      fprintf(f, "display registration unsafe before injection: fmt=%u registered_fmt=%u reset=%u registrations=%u readded=%u index=%u count=%u memory_type=%u\n",
              fmt, gst[11], reset, gst[12], gst[13], gst[1], gst[8], gst[14]); fclose(f); return 1;
    }
  }
#endif
#ifdef GK_FOCUS_PAUSE
  struct focus_watch focus_watch;
  /* A readable, game-focused Shell log is required before touching the GPU.
   * This leaves the published v0.6 and earlier trial binaries unchanged. */
  if (!focus_watch_init(&focus_watch, f)) {
    fprintf(f, "focus preflight failed; refusing frame generation\n");
    fclose(f); return 1;
  }
#endif
  #if !defined(LPZ_HEADLESS) || defined(LPZ_TIMING_ONLY)
  if (!apply_live_fps(pid, f)) {
    fclose(f); notify("LPZ Framegen: live FPS setup failed; see mihawk.txt"); return 1;
  }
  #endif
  /* quadro extra: so com o 4o buffer (boot3 da Private). Conta corrente da tela em unidades de 1 atualizacao (16,67 ms) */
  s.gen_idx2 = -1;
  if (gst[9] == 2) {
    /* desligado por padrao: com a GPU no limite (cidade), a rede 2x atrasou o jogo (35 -> 36,6 ms) e piorou.
     * Para testar: criar /data/lpz/quadro_extra */
    g_gen2 = g_gen + 0x2000000; s.gen_idx2 = (int32_t)gst[1] + 1; s.dbl_on = !access("/data/lpz/quadro_extra", F_OK);
    uint64_t a0 = rd_tsc(); usleep(200000); g_tsc_mhz = (rd_tsc() - a0) / 200000.0;
    s.dbl_ticks = (uint64_t)(16.6667 * 1000.0 * g_tsc_mhz);
    fprintf(f, "extra frame: on (clock %.1f MHz, live display count)\n", g_tsc_mhz);
  }
  if (!s.fn_dmsize || !s.fn_alloc || !s.fn_map || !s.fn_munmap || !s.fn_release || !s.fn_submit || !s.fn_setflip || !s.fn_mmap || !s.fn_wait || !g_game[0] || !g_game[1]) {
    fclose(f); notify("LPZ Framegen: unresolved symbol"); return 1;
  }
  /* the memory we borrow must be free: zero, or our own routine/state left by an earlier start in this game session.
   * Another game patch living there would be overwritten and the game would crash (LPZ PR #12) */
  { static uint8_t was[sizeof BLOB], st[0xF00];   /* only the bytes we write: VI-Patch keeps code at 0x936B880, inside MH_BLOB_MAX but past our routine */ int used = 0;
    _Static_assert(sizeof BLOB <= MH_BLOB_MAX, "blob too large for the free code area");
#ifdef GK_CLOSE_DRAIN
    _Static_assert(sizeof BLOB <= 0x936B880ULL - MH_BLOB_ADDR,
                   "close hook overlaps VI-Patch's code cave");
#endif
    if (kernel_proc_copyout(pid, MH_BLOB_ADDR, was, sizeof was) || kernel_proc_copyout(pid, MH_STATE_ADDR, st, sizeof st)) { fprintf(f, "read failed (free area)\n"); fclose(f); return 1; }
    if (memcmp(was, BLOB, 20)) for (size_t j = 0; j < sizeof was; j++) used |= was[j];            /* not our routine */
    if (*(uint64_t *)st != MH_MAGIC) {
#ifdef GK_DRS40
      const size_t drs_off = __builtin_offsetof(struct mh_state, drs_scale_bits);
      uint32_t seeded = 0;
      memcpy(&seeded, st + drs_off, sizeof seeded);
      if (seeded != drs40_scale_bits(GK_DRS_START_PCT)) used = 1;
      for (size_t j = 0; j < sizeof st; j++)
        if (j < drs_off || j >= drs_off + sizeof seeded) used |= st[j];
#else
      for (size_t j = 0; j < sizeof st; j++) used |= st[j];       /* not our state */
#endif
    }
    if (used) { fprintf(f, "code or state area already in use (another game patch?)\n"); fclose(f);
                notify("LPZ Framegen: another game patch uses the same memory - remove it and restart the game"); return 1; } }
  /* monta tudo antes de tocar no jogo */
  if (kernel_proc_copyin(pid, &s, MH_STATE_ADDR, sizeof s)) { fprintf(f, "state write failed\n"); fclose(f); return 1; }
  int rc = write_code(pid, MH_BLOB_ADDR, BLOB, sizeof BLOB);
  uint8_t chk[16]; kernel_proc_copyout(pid, MH_BLOB_ADDR, chk, 16);
  if (rc || memcmp(chk, BLOB, 16)) { fprintf(f, "blob write failed\n"); fclose(f); notify("LPZ Framegen: injection failed"); return 1; }
  uint64_t magic = MH_MAGIC; kernel_proc_copyin(pid, &magic, MH_STATE_ADDR, 8);
#ifdef GK_CLOSE_DRAIN
  /* The close hook is active before the generated-frame flip hook. Restore
   * it if the latter cannot be installed; the game then closes normally. */
  uint64_t close_mine = MH_BLOB_ADDR + BLOB_CLOSE_OFF, close_check = 0;
  int close_rc = write_code(pid, MH_UNREG_GOT, &close_mine, sizeof close_mine);
  if (!close_rc) close_rc = kernel_proc_copyout(pid, MH_UNREG_GOT, &close_check, sizeof close_check);
  if (close_rc || close_check != close_mine) {
    write_code(pid, MH_UNREG_GOT, &unreg_got, sizeof unreg_got);
    fprintf(f, "close drain hook failed rc=%d readback=%#lx; refusing GPU injection\n", close_rc, close_check);
    fclose(f); return 1;
  }
  fprintf(f, "close drain hook armed: unregister GOT %#lx -> %#lx\n", (uint64_t)MH_UNREG_GOT, close_mine);
#endif
  int32_t rel = (int32_t)(MH_BLOB_ADDR - (HOOK + 5));
  uint8_t mine[5] = {0xe8}; memcpy(mine + 1, &rel, 4);
  rc = write_code(pid, HOOK, mine, 5); fprintf(f, "hook rc=%d\n", rc);
#ifdef GK_CLOSE_DRAIN
  if (rc) {
    write_code(pid, MH_UNREG_GOT, &unreg_got, sizeof unreg_got);
    fprintf(f, "flip hook failed; close drain hook rollback attempted\n");
    fclose(f); return 1;
  }
#endif
  /* In the headless build there is no menu or shortcut, so leave the game's
   * pad-read import untouched. */
  #if !defined(LPZ_HEADLESS) || defined(GK_MENU)
  /* gancho do controle: troca o ponteiro do scePadReadState na GOT do jogo */
  uint64_t pad_orig = kernel_proc_getlong(pid, MH_PAD_GOT), pad_mine = MH_BLOB_ADDR + BLOB_PAD_OFF;
  int pad_rc = -1;
  if (pad_orig && pad_orig != pad_mine) {
    kernel_proc_copyin(pid, &pad_orig, MH_STATE_ADDR + __builtin_offsetof(struct mh_state, fn_padread), 8);
    pad_rc = write_code(pid, MH_PAD_GOT, &pad_mine, 8);
  }
  fprintf(f, "controller: scePadReadState=%#lx hook rc=%d\n", pad_orig, pad_rc);
  #ifdef GK_MENU
  if (pad_rc) notify("gk-lzp-lsfg: controller hook failed; in-game menu unavailable");
  #endif
  #endif
#define RD() kernel_proc_copyout(pid, MH_STATE_ADDR, &s, sizeof s)
#define SETI(field, val) do { int32_t _v = (val); kernel_proc_copyin(pid, &_v, MH_STATE_ADDR + __builtin_offsetof(struct mh_state, field), 4); } while (0)
  int i;
  int alive = 1;
  for (i = 0; i < 50; i++) { usleep(100000); alive = !RD(); if (!alive || s.stage == 3 || s.stage < 0) break; }
  if (!alive) {   /* the game's memory can no longer be read: it crashed or closed. Nothing to uninstall in a dead process */
    fprintf(f, "game gone after %d ms during setup\n", (i + 1) * 100);
    fclose(f); notify("LPZ Framegen: the game closed while frame generation was starting"); return 1;
  }
  fprintf(f, "allocation: stage=%d fmt=%d rc_alloc=%#x rc_map=%#x va=%#lx stg=%#lx\n", s.stage, s.fmt, s.rc_alloc, s.rc_map, s.va, s.stg);
  if (s.fmt != 28 && s.fmt != 24) { fprintf(f, "unknown game display format %d; no frame generation\n", s.fmt); fclose(f); return 1; }
  g_disp_fmt = s.fmt == 24 ? 50u : 56u;
  g_hdr = s.fmt == 24;
  fprintf(f, "display path: %s, game format=%u, GPU colour format=%u, %s without Guard\n",
          g_hdr ? "HDR" : "SDR", s.fmt, g_disp_fmt,
#ifdef GK_LSFG_ONLY
          "LSFG"
#else
          "MihawkGen"
#endif
          );
  if (g_hdr) notify("gk-lpz: HDR pipeline selected; checking generated frames");
#ifdef GK_MENU
  gk_hdr_push(pid, g_hdr);
  gk_sharp_push(pid);
#endif
  g_stg = s.stg;
  if (s.stage == 3 && g_stg) {   /* teste da area de passagem: 64 bytes ida e volta */
    uint8_t t1[64], t2[64]; for (int j = 0; j < 64; j++) t1[j] = (uint8_t)(j * 7 + 1);
    int r1 = kernel_proc_copyin(pid, t1, g_stg, 64), r2 = kernel_proc_copyout(pid, g_stg, t2, 64);
    fprintf(f, "staging test: copyin=%d copyout=%d equal=%d\n", r1, r2, !memcmp(t1, t2, 64));
    if (r1 || r2 || memcmp(t1, t2, 64)) g_stg = 0;
  }
#ifdef GK_HDR_AUTO
  /* A display-mode change can race the injector while it builds its GPU
   * tables. Recheck after the blob has run, before uploading any lists. */
  int display_stable = 1;
  { uint32_t cave[15] = {0}, reset = 0; uint64_t buf0 = 0, buf1 = 0;
    if (kernel_proc_copyout(pid, MH_CAVE_STATE, cave, sizeof cave) ||
        kernel_proc_copyout(pid, BASE + 0xE3BDD40u, &reset, sizeof reset) ||
        kernel_proc_copyout(pid, BASE + 0xE3BEE20u, &buf0, sizeof buf0) ||
        kernel_proc_copyout(pid, BASE + 0xE3BEE40u, &buf1, sizeof buf1) ||
        cave[0] != 2 || cave[11] != (uint32_t)s.fmt || reset ||
        cave[12] != cave[13] || cave[12] != s.display_reg_count ||
        (g_hdr && cave[14] != 12) ||
        buf0 != s.display_buf0 || buf1 != s.display_buf1) display_stable = 0;
    if (!display_stable) fprintf(f, "display changed during injector setup: state=%u registered_fmt=%u current_fmt=%d reset=%u registrations=%u; refusing GPU upload\n",
                                 cave[0], cave[11], s.fmt, reset, cave[12]);
  }
#endif
  if (g_guard_msg != -2) fprintf(f, "guard: setup type %d crashed in the previous session; back to mode %d\n", g_guard_msg, g_set.modo);
  guard_set(s.pipe_kind);
  int ok = s.stage == 3 && g_stg
#ifdef GK_HDR_AUTO
           && display_stable
#endif
           ? pipe_upload(pid, f, &s) : 0;
  /* a start refused with the game still running is not a crash: clear the marker, or the next start would switch this mode
   * off and say it crashed (issue #11) */
  if (!ok && !RD()) { remove(MODE_GUARD); g_guard_on = 0; fprintf(f, "guard: setup refused without a crash, marker removed\n"); }
  if (ok && MODE == 1) {
    uint32_t mark = 0;
    uint32_t prog = 0, lastprog = 0;
    for (i = 0; i < 60; i++) {
      usleep(100000); RD(); if (s.stage < 0) break;
      kernel_proc_copyout(pid, g_va + MP_OFF_MARK, &prog, 4);
      if (prog != lastprog) { fprintf(f, "  t=%d00ms etapa concluida=%#x (passe %d)\n", i + 1, prog, (int)prog - 0x1001); lastprog = prog; }
      kernel_proc_copyout(pid, g_va + MP_OFF_MARK + 64, &mark, 4); if (mark == MH_DONE_VALUE) break;
    }
    fprintf(f, "foto: stage=%d rc_submit=%#x marcador=%#x apos %d00 ms\n", s.stage, s.rc_submit, mark, i + 1);
    if (mark == MH_DONE_VALUE) {
      dump(pid, img_addr(MP_IMG_SNAP0), 960 * 540 * 4, "/data/lpz/mh/entrada0.rgba");
      dump(pid, img_addr(MP_IMG_SNAP1), 960 * 540 * 4, "/data/lpz/mh/entrada1.rgba");
      int fin = 0; for (int q = 0; q < MP_NPASSES; q++) if (MP_PASSES[q].mode == 0) fin = q;
      int last_flow = MP_PASSES[fin].img[2], last_mask = MP_PASSES[fin].img[3];
      dump(pid, img_addr(last_flow), MP_IMAGES[last_flow].w * MP_IMAGES[last_flow].h * 8, "/data/lpz/mh/fluxo.rgba16f");
      dump(pid, img_addr(last_mask), MP_IMAGES[last_mask].w * MP_IMAGES[last_mask].h * 8, "/data/lpz/mh/mascara.rgba16f");
      /* quadro gerado: 3840x2160 -> 1920x1080 (um pixel a cada 2) */
      uint8_t *big = malloc(0x1fe0000); uint32_t *half = malloc(1920 * 1080 * 4);
      if (big && half && !kernel_proc_copyout(pid, g_gen, big, 0x1fe0000)) {
        for (int y = 0; y < 1080; y++) for (int x = 0; x < 1920; x++) {
          uint32_t sx = x * 2, sy = y * 2;
          size_t local = ((sy << 4) & 0x70u) ^ ((sy << 5) & 0xf00u) ^ ((sy << 9) & 0x1000u) ^ ((sy << 8) & 0x4000u) ^
                         ((sx << 2) & 0x0cu) ^ ((sx << 5) & 0x380u) ^ ((sx << 4) & 0x400u) ^ ((sx << 6) & 0x800u) ^ ((sx << 9) & 0xa000u);
          size_t off = ((size_t)(sy / 128) * 30 + sx / 128) * 0x10000 + local;
          half[y * 1920 + x] = *(uint32_t *)(big + off);
        }
        FILE *o = fopen("/data/lpz/mh/gerado.rgba", "wb"); if (o) { fwrite(half, 4, 1920 * 1080, o); fclose(o); }
      }
      fprintf(f, "arquivos salvos (fluxo %dx%d)\n", MP_IMAGES[last_flow].w, MP_IMAGES[last_flow].h);
    }
  } else if (ok && MODE == 2) {
#ifdef AUTO
    notify(g_vg_hold ? "LPZ Framegen: pipeline ready, waiting for game vectors"
                     : "LPZ Framegen: pipeline started, checking generated frames");
#else
    notify("LPZ Framegen: MihawkGen ON for 30 s");
#endif
    uint64_t lc = 0, lg = 0;
#ifdef AUTO
    /* modo automatico: ligada ate o jogo fechar (o jogo fechando libera tudo sozinho) */
    int t_vg_on = 0, active_reported = 0;
    #ifndef LPZ_HEADLESS
    int t_switch = 0; uint64_t gen_switch = 0;
    #endif
    #ifdef GK_DRS40
    struct drs40_ctrl drs_ctrl = {.pct = GK_DRS_START_PCT};
    #ifdef GK_MENU
    drs_ctrl.target_milli = (unsigned)gk_session_fps() * 1000u;
    #endif
    #endif
    for (int t = 0; ; t++) {
#ifdef GK_CLOSE_DRAIN
      static int close_reported;
#endif
      for (int q = 0; q < 100; q++) {                /* controle: 100 leituras por segundo */
        usleep(10000);
#ifdef GK_FOCUS_PAUSE
        if (q % 5 == 0) focus_watch_tick(&focus_watch, pid, f);
#endif
#ifdef GK_CLOSE_DRAIN
        if (!close_reported && q % 10 == 0) {
          uint32_t seen = 0;
          if (!kernel_proc_copyout(pid, MH_STATE_ADDR + __builtin_offsetof(struct mh_state, close_seen), &seen, sizeof seen) && seen) {
            close_reported = 1;
            if (!kernel_proc_copyout(pid, MH_STATE_ADDR, &s, sizeof s)) {
              fprintf(f, "close drain entered: calls=%u result=%u active=%u\n",
                      s.close_calls, s.close_drain_result, s.flip_active);
              fsync(fileno(f));
            }
          }
        }
#endif
        #ifndef LPZ_HEADLESS
        uint32_t b = 0; kernel_proc_copyout(pid, MH_STATE_ADDR + __builtin_offsetof(struct mh_state, pad_buttons), &b, 4);
        struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
        menu_tick(pid, b, (uint64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000, f);
        #elif defined(GK_MENU)
        if (pad_rc == 0) {
          uint32_t b = 0;
          if (!kernel_proc_copyout(pid, MH_STATE_ADDR + __builtin_offsetof(struct mh_state, pad_buttons), &b, 4)) {
            struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
            gk_menu_tick(pid, b, (uint64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000, f);
          }
        }
        #endif
        if (s.stage == 5 && s.pipe_kind >= 1 && s.pipe_kind <= LP_NPIPES && (q & 1) == 0) gpu_time_sample(pid, &s);
      }
      if (t % 10 == 9) gpu_time_report(f);
      RD(); ov_update(pid, &s);
      #ifdef GK_DRS40
      if (drs_ctrl.cooldown_windows != 0xffffffffu)
        drs40_tick(&drs_ctrl, pid, f, &s, focus_watch.paused);
      #endif
#ifdef GK_MENU
      if (pad_rc == 0 && (t == 10 || t % 60 == 30))
        fprintf(f, "t=%d pad: reads=%u handles=%u buttons_seen=%#x masked=%u rc=%d menu=%d\n", t, s.pad_seq,
                s.gk_pad_handles, s.pad_or, s.pad_masked, (int)s.pad_rc, g_menu_open);
      if (t % 30 == 15 && g_gk_tsc_mhz > 0) {
        static uint32_t last_waits, last_resync; static uint64_t last_ticks;
        uint32_t w = s.pace_waits - last_waits;
        fprintf(f, "t=%d fps lock: %s target=%d waits=%u avg_wait=%.2f ms resync=%u\n", t, s.pace_ticks ? "on" : "off",
                gk_session_fps(), w, w ? (s.pace_wait_ticks - last_ticks) / g_gk_tsc_mhz / 1000.0 / w : 0.0,
                s.pace_resync - last_resync);
        last_waits = s.pace_waits; last_resync = s.pace_resync; last_ticks = s.pace_wait_ticks;
      }
#endif
      if (!active_reported && s.stage == 5 && s.gen_frames >= 10) {
        active_reported = 1;
        fprintf(f, "generated flip requests observed: game flip calls=%lu generated=%lu stage=%d\n", s.calls, s.gen_frames, s.stage);
        notify("LPZ Framegen: generated flip requests recorded");
      }
      #ifndef LPZ_HEADLESS
      if (s.stage == 5 && want_kind() != s.pipe_kind && !g_menu_open) {   /* so depois de fechar o menu: nada de modos no caminho */
        guard_set(want_kind());   /* troca de modo pelo menu: desmonta e monta o outro */
        uint32_t old_kind = s.pipe_kind; int r = pipe_switch(pid, f, &s, want_kind());
        snprintf(g_msg, sizeof g_msg, r ? "  Ready: %s" : "  Switch failed: reverting", MODO_NAME[g_set.modo]);
        if (!r) { static const int K2M[] = {0, 1, 1, 1, 2, 4, 3, 5, 6, 7, 8}; g_set.modo = old_kind <= 10 ? K2M[old_kind] : 1; if (old_kind >= 1 && old_kind <= 3) g_set.fluxo = (int)old_kind - 1; pipe_switch(pid, f, &s, old_kind); }
        ui_push(pid);
        RD(); t_switch = t; gen_switch = s.gen_frames;
      }
      if (g_dev_phase != 1 && !g_blind && (g_modo_saved != g_set.modo || g_fluxo_saved != g_set.fluxo) && want_kind() == s.pipe_kind && t - t_switch >= 10 && s.gen_frames > gen_switch + 200) {
        g_modo_saved = g_set.modo; g_fluxo_saved = g_set.fluxo; settings_save(); fprintf(f, "modo %d confirmado e gravado\n", g_set.modo);
      }
      #endif
      if (g_guard_on && t - g_guard_t >= 15 && s.stage == 5 && s.gen_frames + s.solo_frames > g_guard_frames + 300) { remove(MODE_GUARD); g_guard_on = 0; if (s.pipe_kind < 16) g_kind_ok[s.pipe_kind] = 1; fprintf(f, "protecao: modo %u ok\n", s.pipe_kind); }
      if (!g_guard_on && g_guard_t < 0) { g_guard_t = t; g_guard_frames = s.gen_frames + s.solo_frames; g_guard_on = 1; }
      if (t == 30 && g_ib && s.gen_frames + s.solo_frames > 300) { remove("/data/lpz/ib_em_teste"); fprintf(f, "lista por ponteiro: ok\n"); }
      if (!access("/data/lpz/capturar", F_OK)) { remove("/data/lpz/capturar"); capture(pid, f, &s); RD(); }
      /* Capture (test) mode: 10 captures by itself, 5 s apart, once the game textures are found (no file to create) */
      /* dev builds (WITH_CAP): once per game session, 90 s after frame gen starts in Balanced, switch to Capture by itself,
       * take 10 captures 3 s apart, and switch back to Balanced. Not saved to the config. Off with captura_auto=0, and skipped
       * when capture crashed the game last time (crash marker of kind 5) */
      { static int auto_caps;
        if (g_cap_key == 1 && g_dev_phase != 0) { g_cap_key = 2; notify("LPZ Framegen dev: already captured this session"); }
        if (g_has_cap && g_dev_phase == 0 && g_guard_msg != 5 && s.stage == 5 && !g_vg_hold && !g_menu_open &&
            (s.pipe_kind == 9 || s.pipe_kind == 10) && ((g_auto_cap && t - t_vg_on >= 90) || g_cap_key == 1)) {
          if (g_cap_key == 1) g_cap_key = 2;
          g_dev_phase = 1; g_dev_modo = g_set.modo; g_set.modo = 4;
          fprintf(f, "t=%d captura automatica: comeco\n", t);
          notify("LPZ Framegen dev: capturing for 30 s - keep doing what you were doing");
        }
        if (s.pipe_kind == 5 && s.stage == 5 && !g_vg_hold && auto_caps < 10 && t % 3 == 0) {
          auto_caps++;
          { char pre[64]; snprintf(pre, sizeof pre, "/data/lpz/cap%d_", ++g_cap_n); cap_once(pid, f, &s, pre, 1); }   /* quiet: one notification at the start and one at the end */
          RD();
          if (auto_caps == 10) {
            if (g_dev_phase == 1) { g_dev_phase = 2; g_set.modo = g_dev_modo; fprintf(f, "t=%d captura automatica: fim, voltando ao modo %d\n", t, g_set.modo);
                                    notify("LPZ Framegen dev: captures done - back to 60 FPS"); }
            else notify("LPZ Framegen: 10 captures done - switch back to Balanced");
          } } }
      if (!access("/data/lpz/gravar", F_OK)) { remove("/data/lpz/gravar"); record(pid, f, &s); RD(); }
      if (t == 20 || (t > 0 && t % 120 == 0)) space_report(f, &s);
      if (g_vg_hold && s.stage == 5 && t % 5 == 0 && s.pipe_kind >= 1 && s.pipe_kind <= LP_NPIPES && LP_PIPES[s.pipe_kind - 1]->need_ext) {
        uint64_t a0 = g_ext_addr[0], a1 = g_ext_addr[1], a2 = g_ext_addr[2], a7 = g_ext_addr[7];
        if (ext_scan(pid, f) && ext_ready() && ext_fits(LP_PIPES[s.pipe_kind - 1])) {
          int r = (g_ext_addr[0] != a0 || g_ext_addr[1] != a1 || g_ext_addr[2] != a2 || g_ext_addr[7] != a7) ? lsfg_rebuild(pid, f, &s) : 1;
          if (r) { g_vg_hold = 0; apply_live(pid); t_vg_on = t; fprintf(f, "t=%d game vectors ready: frame gen on\n", t);
                   notify("LPZ Framegen: ready - frame generation ON"); }
        }
        RD();
      }
      if (!g_vg_hold && t_vg_on >= 0 && (t == t_vg_on + 30 || t == t_vg_on + 120) && s.stage == 5 && s.pipe_kind >= 1 && s.pipe_kind <= LP_NPIPES && LP_PIPES[s.pipe_kind - 1]->need_ext) {
        uint64_t a0 = g_ext_addr[0], a1 = g_ext_addr[1], a2 = g_ext_addr[2], a7 = g_ext_addr[7];
        fprintf(f, "t=%d searching the game textures again\n", t);
        if (ext_scan(pid, f) && (g_ext_addr[0] != a0 || g_ext_addr[1] != a1 || g_ext_addr[2] != a2 || g_ext_addr[7] != a7) && ext_fits(g_lp)) {
          int r = lsfg_rebuild(pid, f, &s); fprintf(f, "  texturas mudaram: tabelas e listas refeitas ok=%d\n", r);
        }
        RD();
      }
#ifdef GK_CHARFIX
      if (g_cf_dirty && s.stage == 5 && s.pipe_kind >= 1 && s.pipe_kind <= LP_NPIPES && g_lp && g_lp->cf) {   /* fix switched: lists without / with its passes */
        g_cf_dirty = 0; int held = g_vg_hold;
        g_vg_hold = 1; apply_live(pid);
        int r = lsfg_rebuild(pid, f, &s);
        g_vg_hold = held; apply_live(pid);
        fprintf(f, "t=%d character fix %s: lists rebuilt %s its passes ok=%d\n", t, g_cf_on ? "on" : "off", g_cf_on ? "with" : "without", r);
      }
#endif
#ifdef GK_MENU
      if (g_bar_dirty && s.stage == 5 && s.pipe_kind >= 1 && s.pipe_kind <= LP_NPIPES && g_lp && g_gk_ko >= 0) {   /* status bar switched: lists without / with its passes */
        g_bar_dirty = 0; int held = g_vg_hold;
        g_vg_hold = 1; apply_live(pid);
        int r = lsfg_rebuild(pid, f, &s);
        g_vg_hold = held; apply_live(pid);
        fprintf(f, "t=%d status bar %s: lists rebuilt %s its passes ok=%d\n", t, g_set.fps ? "on" : "off", g_set.fps ? "with" : "without", r);
      }
#endif
#ifdef GK_SHARP
      if (g_sharp_dirty && s.stage == 5 && s.pipe_kind >= 1 && s.pipe_kind <= LP_NPIPES && g_lp && g_sh_k0 >= 0) {   /* sharpening off / on: lists without / with its passes */
        g_sharp_dirty = 0; int held = g_vg_hold;
        g_vg_hold = 1; apply_live(pid);
        int r = lsfg_rebuild(pid, f, &s);
        g_vg_hold = held; apply_live(pid);
        fprintf(f, "t=%d sharpening %d, colour %d: lists rebuilt %s their passes ok=%d\n", t, g_sharp, g_colour, g_sharp || g_colour ? "with" : "without", r);
      }
#endif
#ifdef GK_POST
      if (t > 0 && t % 10 == 0) gk_po_log(pid, f, t);
      /* the UI layer not found yet (the quick search stops early): a full search now and then, the lists rebuilt with it */
      if (g_po_ready && !g_ext_addr[7] && s.stage == 5 && (t == 45 || t == 90 || t == 180 || t == 300) && ext_fits(g_lp)) {
        fprintf(f, "t=%d UI layer: searching\n", t);
        g_ext_quick = 0;
        if (ext_scan(pid, f) && g_ext_addr[7]) {
          int held = g_vg_hold; g_vg_hold = 1; apply_live(pid);
          int r = lsfg_rebuild(pid, f, &s);
          g_vg_hold = held; apply_live(pid);
          fprintf(f, "t=%d UI layer found: lists rebuilt ok=%d\n", t, r);
        }
        RD();
      }
#endif
      /* profundidade: a GPU conta, a cada quadro, quantas amostras de cada candidata tem conteudo (e[4] a escolhida,
       * e[5] a outra). Dirigindo, a do jogo esta cheia e a outra (do menu) vazia; se a escolhida ficar vazia 2 s e a
       * outra cheia, troca (tabelas refeitas). A que provar conteudo fica preferida nas buscas seguintes. */
      if (!g_vg_hold && s.stage == 5 && s.pipe_kind >= 1 && s.pipe_kind <= LP_NPIPES &&
          (LP_PIPES[s.pipe_kind - 1]->need_ext || (LP_PIPES[s.pipe_kind - 1]->cf && g_cf_on && g_set.fg))) {   /* fix off: its passes return at once, nothing to read */
        static int empty, logt = -100; int ei = -1;
        for (uint32_t i = 0; i < g_lp->nimages; i++) if (g_lp->images[i].w == 64 && g_lp->images[i].h == 1 && g_lp->images[i].fmt == 22) ei = (int)i;
        uint32_t mx[12] = {0}, e[32] = {0};
        if (ei >= 0) for (int q = 0; q < 12; q++) { if (!kernel_proc_copyout(pid, lp_img_addr(ei), e, sizeof e)) for (int z = 0; z < 12; z++) if (e[z] > mx[z]) mx[z] = e[z]; usleep(3000); }
        uint32_t smp = (mx[0] / 4u) * (mx[1] / 4u);
        if (smp && mx[4] > smp / 5u && !g_dp_good) { g_dp_good = g_ext_addr[1]; fprintf(f, "t=%d depth %#lx has content: preferred\n", t, g_dp_good); }
        /* The first gameplay candidate can become a menu/empty surface later.
         * Compare both candidates for two samples before changing descriptors.
         * Counts sometimes exceed the nominal sample total, so use their
         * relative ratio as well as a minimum signal from the alternative. */
        empty = (smp && g_ext_addr[6] && mx[5] > smp / 20u &&
                 mx[4] < smp / 10u && (uint64_t)mx[4] * 12u < mx[5]) ? empty + 1 : 0;
        if (t - logt >= 10) { logt = t; fprintf(f, "t=%d depth: chosen %#lx content %u, other %#lx content %u (of %u samples), changed %u\n", t, g_ext_addr[1], mx[4], g_ext_addr[6], mx[5], smp, mx[2]);
          if (g_lp->cf && ei >= 0) { float dref; memcpy(&dref, &mx[8], 4);
            const uint32_t bw = e[22] > e[20] ? e[22] - e[20] : 0, bh = e[23] > e[21] ? e[23] - e[21] : 0;   /* the box (last sample) */
            fprintf(f, "t=%d character fix: render %ux%u (DRS40), texture %ux%u, moving %u, broken vectors %u of %u (NaN %u, middle %u of %u, largest %u px), her depth %.5f, area %u blocks in a %ux%u box (window x %u-%u y %u-%u of 1000), %s\n",
                    t, e[12], e[13], mx[0], mx[1], mx[3], mx[9], smp, mx[10], mx[11], mx[6], mx[7], dref, e[24], bw, bh,
                    g_cf_win[0], g_cf_win[1], g_cf_win[2], g_cf_win[3],
                    !e[15] ? "off in the menu" : smp && (uint64_t)mx[9] * 10u > (uint64_t)smp * 9u ? "idle (screen nearly all broken: menu or loading)" :
                    dref > 0.0f ? "active" : "idle (nobody near the centre)"); } }
        if (empty >= 2) {
          empty = 0;
          g_vg_hold = 1; apply_live(pid);  /* do not present while descriptors change */
          uint64_t ta = g_ext_addr[1]; uint32_t tw = g_ext_w[1], th = g_ext_h[1], tsw = g_ext_sw[1], td[8];
          memcpy(td, g_ext_desc[1], sizeof td);
          g_ext_addr[1] = g_ext_addr[6]; g_ext_w[1] = g_ext_w[6]; g_ext_h[1] = g_ext_h[6]; g_ext_sw[1] = g_ext_sw[6]; memcpy(g_ext_desc[1], g_ext_desc[6], sizeof td);
          g_ext_addr[6] = ta; g_ext_w[6] = tw; g_ext_h[6] = th; g_ext_sw[6] = tsw; memcpy(g_ext_desc[6], td, sizeof td);
          int r = lsfg_rebuild(pid, f, &s);
          if (r) { g_dp_good = g_ext_addr[1]; g_vg_hold = 0; apply_live(pid); }
          fprintf(f, "t=%d depth empty (%u of %u): switched to %#lx, rebuilt ok=%d, fg=%d\n", t, mx[4], smp, g_ext_addr[1], r, !g_vg_hold);
        }
      }
      if (find_game() != pid) {
#ifdef GK_CLOSE_DRAIN
        fprintf(f, "close drain: calls=%u result=%u active=%u\n",
                s.close_calls, s.close_drain_result, s.flip_active);
#endif
        fprintf(f, "game closed after %d s, generated=%lu\n", t, s.gen_frames); fclose(f); return 0;
      }
      RD();
      if (t == 10 || t == 30 || t == 90 || (t > 90 && t % 120 == 0)) pace_report(f, &s);
      if (t == 10 || t == 30) {
        uint32_t target_us = 0, hdmi120 = 0;
        int rt = kernel_proc_copyout(pid, BASE + 0xe3be220u, &target_us, 4);
        int rh = kernel_proc_copyout(pid, BASE + 0xdc86600u, &hdmi120, 4);
        fprintf(f, "fps runtime: target_us=%u read=%d hdmi120_status=%u read=%d fliprate_mode=%d rc=%d set=%d\n",
                target_us, rt, hdmi120, rh, s.rate_mode, s.rc_rate, s.rate_set);
        uint32_t regs[2] = {0};
        if (!kernel_proc_copyout(pid, MH_CAVE_STATE + 0x30, regs, sizeof regs))
          fprintf(f, "3rd buffer: extra registrations=%u re-added=%u\n", regs[0], regs[1]);
      }
      if (s.stage == 5) trip_sample(&s);
      if (t % 30 == 0) trip_report(f, t, &s);
      if (t % 30 == 5 && s.pipe_kind >= 1 && g_lp->scr_wave) {    /* registrador de scratch do jogo (guardado pela lista) */
        uint32_t tr = 0xdeadbeef; kernel_proc_copyout(pid, s.va + g_lp->off_mark + 0x100, &tr, 4);
        fprintf(f, "t=%d game TMPRING=%#x (ours=%#x)\n", t, tr, g_lp->scr_waves | ((g_lp->scr_wave >> 10) << 12));
      }
      if (t % 60) { if (s.stage < 0) break; lc = s.calls; lg = s.gen_frames; continue; }
#else
    for (int t = 0; t < DUR; t++) {
      sleep(1); RD(); ov_update(pid, &s);
      if (t == 10 || t == 25) pace_report(f, &s);
#endif
      fprintf(f, "t=%2d stage=%d chamadas/s=%lu gerados/s=%lu palavras=%u skip(esp=%lu ruim=%lu idx=%lu espera=%lu rc=%#x)\n", t + 1, s.stage,
              s.calls - lc, s.gen_frames - lg, s.last_words, s.skip_space, s.skip_bad, s.skip_idx, s.skip_wait, s.wait_rc);
      lc = s.calls; lg = s.gen_frames;
      if (s.stage < 0) break;
    }
  }
  #if !defined(LPZ_HEADLESS) || defined(GK_MENU)
  if (pad_rc == 0) { int r2 = write_code(pid, MH_PAD_GOT, &pad_orig, 8); fprintf(f, "controller restored rc=%d\n", r2); }
  #endif
  SETI(req_stop, 1);
  for (i = 0; i < 50; i++) { usleep(100000); RD(); if (s.stage == 9 || s.stage == -1 || s.stage == -2 || s.stage == -4) break; }
  fprintf(f, "taxa de troca: 60Hz rc=%#x  volta 30Hz rc=%#x\n", s.rc_rate, s.rc_rate_back);
  fprintf(f, "parada: stage=%d munmap=%#x release=%#x gerados=%lu\n", s.stage, s.rc_munmap, s.rc_release, s.gen_frames);
#ifdef GK_HDR_AUTO
  if (s.display_reset_trip) fprintf(f, "display reset detected; generated flips stopped for this game session\n");
#endif
  int urc = write_code(pid, HOOK, ORIG, 5);
  kernel_proc_copyout(pid, HOOK, cur, 5);
  fprintf(f, "desinstalado rc=%d original=%d\n", urc, !memcmp(cur, ORIG, 5));
#ifdef GK_CLOSE_DRAIN
  /* In a still-running game, return the import to the exact pointer seen at
   * installation. A process already gone cannot be written safely. */
  if (find_game() == pid) {
    int cr = write_code(pid, MH_UNREG_GOT, &unreg_got, sizeof unreg_got);
    fprintf(f, "close drain GOT restored rc=%d\n", cr);
  }
#endif
  fclose(f);
#ifdef GK_LSFG_ONLY
  notify(MODE == 1 ? "gk-lzp-lsfg: snapshot ready" : "gk-lzp-lsfg: OFF");
#else
  notify(MODE == 1 ? "LPZ Framegen: MihawkGen snapshot ready" : "LPZ Framegen: MihawkGen OFF");
#endif
  return 0;
}
