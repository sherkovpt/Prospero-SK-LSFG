/* gk theme (GK_MENU): swap the pack's 'menu' and 'overlay' kernels for the ones in gk_kernels.h (gk/menu_gk.comp, the
 * themed menu panel, and gk/overlay_gk.comp, a status bar across the top of the screen).
 *
 * Code: the pack's own copies stay in it; the two kernel table entries move to new code appended after the pack's
 * code, in the space before its descriptor tables.
 * Menu: same bindings, group size and 1472x1088 box, so its passes are unchanged.
 * Status bar: the pack saves and restores only a 273x112 box at (48, 48) around the old counter (the clean pixels the
 * generator needs in the previous frame). A full-width bar needs a 3840 x GK_BAR_H strip instead, so:
 *   - a new image for the strip is added after the pack's images (the GPU allocation grows by its size),
 *   - the save/restore passes of the counter box copy that strip to/from it,
 *   - the counter passes draw over the whole strip and also bind the UI buffer (text and font).
 * Nothing is swapped (the pack's look stays) when /data/lpz/switches/classic-menu exists, when the passes are not
 * exactly the ones lsfg/mklsfg.py writes, or when the code does not fit before the tables.
 * Included by lsfg_build.h in the private-pack (NO_LSFG) build. */
#pragma once
#include <unistd.h>
#include "gk_kernels.h"

#define GK_CLASSIC_FLAG "/data/lpz/switches/classic-menu"
#define GK_BAR_H 48                       /* overlay_gk.comp BARH */
#define GK_OV_X 48
#define GK_OV_Y 48
#define GK_OV_W 273
#define GK_OV_H 112
static struct lp_kernel g_gk_kernels[256];
static unsigned char *g_gk_code;
static uint32_t *g_gk_hip;
static struct lp_pass *g_gk_passes;
static struct lp_image *g_gk_images;

/* the kernel used by every pass that matches; -1 if none or if they disagree */
static int gk_find_kernel(const struct lp_pass *passes, uint32_t npasses, int menu) {
  int k = -1;
  for (uint32_t i = 0; i < npasses; i++) {
    const struct lp_pass *p = &passes[i];
    int m = menu ? (p->nbind == 2 && p->type[0] == 'I' && p->type[1] == 'B' && p->ref[1] == -11)
                 : (p->nbind == 1 && p->type[0] == 'I' && p->ref[0] <= -1 && p->ref[0] >= -3 && p->gx == 35 && p->gy == 14);
    if (!m) continue;
    if (menu && (p->gx != 184 || p->gy != 136)) return -1;   /* 1472 x 1088: the box the pack saves */
    if (k >= 0 && k != p->k) return -1;
    k = p->k;
  }
  return k;
}
/* 1 restore (saved image -> previous frame), 2 save (current frame -> saved image), 0 another pass */
static int gk_box_pass(const struct lp_pipe *lp, const struct lp_pass *p) {
  if (p->nbind != 2 || lp->kernels[p->k].npush != 6) return 0;
  const uint32_t *u = p->push;
  if (u[0] == 0 && u[1] == 0 && u[2] == GK_OV_X && u[3] == GK_OV_Y && u[4] == GK_OV_W && u[5] == GK_OV_H && p->ref[0] >= 0) return 1;
  if (u[0] == GK_OV_X && u[1] == GK_OV_Y && u[2] == 0 && u[3] == 0 && u[4] == GK_OV_W && u[5] == GK_OV_H && p->ref[1] >= 0) return 2;
  return 0;
}

/* returns 1 when the theme is in place; note says what happened */
static int gk_theme_apply(struct lp_pipe *lp, char *note, size_t cap) {
  if (!access(GK_CLASSIC_FLAG, F_OK)) { snprintf(note, cap, "classic menu (switch file)"); return 0; }
  int km = gk_find_kernel(lp->passes, lp->npasses, 1), ko = gk_find_kernel(lp->passes, lp->npasses, 0);
  if (km < 0 || ko < 0 || km == ko || lp->nkernels > 256 ||
      lp->kernels[km].npush != GK_MENU_K_NPUSH || lp->kernels[ko].npush != GK_OVERLAY_K_NPUSH ||
      lp->kernels[km].psbc || lp->kernels[ko].psbc ||
      lp->kernels[km].lx != 8 || lp->kernels[km].ly != 8 || lp->kernels[ko].lx != 8 || lp->kernels[ko].ly != 8) {
    snprintf(note, cap, "classic menu (pack layout not recognised: menu=%d counter=%d)", km, ko);
    return 0;
  }
  /* the counter's saved box: one image, restored and saved at least once each */
  int save = -1, nres = 0, nsav = 0;
  for (uint32_t i = 0; i < lp->npasses; i++) {
    int b = gk_box_pass(lp, &lp->passes[i]);
    if (!b) continue;
    int img = b == 1 ? lp->passes[i].ref[0] : lp->passes[i].ref[1];
    if (save >= 0 && img != save) { save = -2; break; }
    save = img; nres += b == 1; nsav += b == 2;
  }
  if (save < 0 || (uint32_t)save >= lp->nimages || !nres || !nsav || lp->nimages >= 4096) {
    snprintf(note, cap, "classic menu (counter box not recognised: image=%d restores=%d saves=%d)", save, nres, nsav);
    return 0;
  }
  const struct lp_image *si = &lp->images[save];
  uint32_t bsize = si->sw ? ((3840 + 127) / 128) * ((GK_BAR_H + 127) / 128) * 0x10000u   /* 64 KiB tiles of 128x128 */
                          : ((3840u * GK_BAR_H * 4 + 0xffff) & ~0xffffu);
  uint64_t boff = (lp->total - lp->off_images + 0xffff) & ~0xffffULL, total = lp->off_images + boff + bsize;
  #define AL256(x) (((x) + 255u) & ~255u)
  uint32_t om = AL256(lp->code_len), oo = AL256(om + (uint32_t)sizeof GK_MENU_K_CODE);
  uint32_t len = oo + (uint32_t)sizeof GK_OVERLAY_K_CODE;
  #undef AL256
  if (len > lp->off_tables || total > (160ULL << 20)) {
    snprintf(note, cap, "classic menu (no room: code %u > %llu or GPU %llu MiB)", len, (unsigned long long)lp->off_tables,
             (unsigned long long)(total >> 20));
    return 0;
  }
  unsigned char *code = calloc(1, len);
  uint32_t nhip = lp->nhipatch + (uint32_t)(sizeof GK_MENU_K_HIP + sizeof GK_OVERLAY_K_HIP) / 4;
  uint32_t *hip = malloc(nhip * 4);
  struct lp_pass *passes = malloc(lp->npasses * sizeof *passes);
  struct lp_image *images = malloc((lp->nimages + 1) * sizeof *images);
  if (!code || !hip || !passes || !images) {
    free(code); free(hip); free(passes); free(images);
    snprintf(note, cap, "classic menu (out of memory)"); return 0;
  }
  memcpy(code, lp->code, lp->code_len);
  memcpy(code + om, GK_MENU_K_CODE, sizeof GK_MENU_K_CODE);
  memcpy(code + oo, GK_OVERLAY_K_CODE, sizeof GK_OVERLAY_K_CODE);
  memcpy(hip, lp->hipatch, lp->nhipatch * 4);
  uint32_t n = lp->nhipatch;
  for (size_t i = 0; i < sizeof GK_MENU_K_HIP / 4; i++) hip[n++] = om / 4 + GK_MENU_K_HIP[i];
  for (size_t i = 0; i < sizeof GK_OVERLAY_K_HIP / 4; i++) hip[n++] = oo / 4 + GK_OVERLAY_K_HIP[i];
  memcpy(g_gk_kernels, lp->kernels, lp->nkernels * sizeof *g_gk_kernels);
  g_gk_kernels[km].off = om; g_gk_kernels[km].rsrc1 = GK_MENU_K_RSRC1; g_gk_kernels[km].rsrc2 = GK_MENU_K_RSRC2;
  g_gk_kernels[km].scratch = 0;
  g_gk_kernels[ko].off = oo; g_gk_kernels[ko].rsrc1 = GK_OVERLAY_K_RSRC1; g_gk_kernels[ko].rsrc2 = GK_OVERLAY_K_RSRC2;
  g_gk_kernels[ko].scratch = 0;
  /* the strip image, and the passes that use the counter box */
  memcpy(images, lp->images, lp->nimages * sizeof *images);
  const int bar = (int)lp->nimages;
  images[bar] = *si;
  images[bar].off = (uint32_t)boff; images[bar].size = bsize; images[bar].w = 3840; images[bar].h = GK_BAR_H;
  memcpy(passes, lp->passes, lp->npasses * sizeof *passes);
  const uint16_t gx = 3840 / 8, gy = GK_BAR_H / 8;
  for (uint32_t i = 0; i < lp->npasses; i++) {
    struct lp_pass *p = &passes[i];
    int b = gk_box_pass(lp, &lp->passes[i]);
    if (b) {
      for (int j = 0; j < 6; j++) p->push[j] = 0;
      p->push[4] = 3840; p->push[5] = GK_BAR_H;
      p->ref[b == 1 ? 0 : 1] = (int16_t)bar;
      p->gx = gx; p->gy = gy;
    } else if (p->k == ko && p->nbind == 1) {
      p->nbind = 2; p->type[1] = 'B'; p->ref[1] = -11;
      p->gx = gx; p->gy = gy;
    }
  }
  free(g_gk_code); free(g_gk_hip); free(g_gk_passes); free(g_gk_images);
  g_gk_code = code; g_gk_hip = hip; g_gk_passes = passes; g_gk_images = images;
  lp->kernels = g_gk_kernels; lp->code = code; lp->code_len = len; lp->hipatch = hip; lp->nhipatch = nhip;
  lp->passes = passes; lp->images = images; lp->nimages++; lp->total = total;
  snprintf(note, cap, "gk theme (menu kernel %d, status bar kernel %d, strip image %d, %d+%d box passes)", km, ko, bar, nres, nsav);
  return 1;
}
