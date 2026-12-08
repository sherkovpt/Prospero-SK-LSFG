/* gk theme (GK_MENU): swap the pack's 'menu' and 'overlay' kernels for the themed ones in gk_kernels.h.
 *
 * The pack's own copies stay in it; only the kernel table entries move to new code appended after the pack's code,
 * in the space before its descriptor tables. The new kernels keep the old bindings, push constants, group size and
 * drawing boxes, so the passes and command lists are unchanged. Nothing is swapped (the pack's look stays) when:
 *   - /data/lpz/switches/classic-menu exists,
 *   - the passes that use either kernel are not exactly the ones mklsfg.py writes (bindings, dispatch size),
 *   - the new code does not fit before the tables.
 * Included by lsfg_build.h in the private-pack (NO_LSFG) build. */
#pragma once
#include <unistd.h>
#include "gk_kernels.h"

#define GK_CLASSIC_FLAG "/data/lpz/switches/classic-menu"
static struct lp_kernel g_gk_kernels[256];
static unsigned char *g_gk_code;
static uint32_t *g_gk_hip;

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

/* returns 1 when both kernels were swapped; note says what happened */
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
  #define AL256(x) (((x) + 255u) & ~255u)
  uint32_t om = AL256(lp->code_len), oo = AL256(om + (uint32_t)sizeof GK_MENU_K_CODE);
  uint32_t len = oo + (uint32_t)sizeof GK_OVERLAY_K_CODE;
  #undef AL256
  if (len > lp->off_tables) { snprintf(note, cap, "classic menu (no room: %u > %llu)", len, (unsigned long long)lp->off_tables); return 0; }
  unsigned char *code = calloc(1, len);
  uint32_t nhip = lp->nhipatch + (uint32_t)(sizeof GK_MENU_K_HIP + sizeof GK_OVERLAY_K_HIP) / 4;
  uint32_t *hip = malloc(nhip * 4);
  if (!code || !hip) { free(code); free(hip); snprintf(note, cap, "classic menu (out of memory)"); return 0; }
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
  free(g_gk_code); free(g_gk_hip);
  g_gk_code = code; g_gk_hip = hip;
  lp->kernels = g_gk_kernels; lp->code = code; lp->code_len = len; lp->hipatch = hip; lp->nhipatch = nhip;
  snprintf(note, cap, "gk theme (menu kernel %d, counter kernel %d)", km, ko);
  return 1;
}
