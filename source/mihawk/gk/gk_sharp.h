/* Sharpening (GK_SHARP): two passes added to the private LSFG pack at load, run on the real frame at the very start of
 * the list, before LSFG reads it (gk/sharpen.comp: AMD FidelityFX RCAS in place, tile by tile). LSFG then builds the
 * generated frame from sharpened real frames, so both look equally sharp for the price of one sharpening a real frame.
 *
 * What changes in the pipe (nothing in the pack file):
 *   code      the two kernels after the pack's code (and the theme's and the character fix's)
 *   tables    moved past the end of the GPU allocation again, sized for the two pairs of passes more
 *   images    EDGE: the four edges of every 64x64 tile of the frame (60 x 34 tiles x 256 words, about 2 MiB)
 *   passes    edges + rcas at the start of the frame generation list (mode 2) and before the game-only list's first pass
 *             (mode 4), so the frame looks the same with frame generation paused (menu open)
 * The level is UI buffer byte 5 (gk_menu.h GK_UI_SHARP), read by the passes every frame: switching between Low, Medium
 * and High changes nothing else. With Off, the frame generation lists are rebuilt without the passes (lp_skip_idle);
 * the game-only lists keep them (they run while the others are rebuilt) and they return at once.
 * Included by lsfg_build.h in the private-pack (NO_LSFG) build, after gk_charfix.h. */
#pragma once
#include "gk_sharpen_kernels.h"

#define GK_SH_NK 2
#define GK_SH_TX 60                              /* sharpen.comp NTX x NTY: one 16x16 group a 64x64 tile */
#define GK_SH_TY 34
#define GK_SH_EDGE_SZ (GK_SH_TX * GK_SH_TY * 256u * 4u)
static struct lp_kernel g_sh_kernels[256];
static struct lp_image *g_sh_images;
static struct lp_pass *g_sh_passes;
static unsigned char *g_sh_code;
static uint32_t *g_sh_hip;
static int g_sh_k0 = -1;                         /* the first of the two kernels once the passes are in */
static int gk_sh_is_pass(const struct lp_pass *p) { return g_sh_k0 >= 0 && p->k >= (uint32_t)g_sh_k0 && p->k < (uint32_t)g_sh_k0 + GK_SH_NK; }

static void gk_sh_pass(struct lp_pass *p, int k, uint8_t mode, int16_t edge) {
  memset(p, 0, sizeof *p);
  p->k = (uint8_t)k; p->mode = mode; p->nbind = 4; p->gx = GK_SH_TX; p->gy = GK_SH_TY;
  memcpy(p->type, "IBBB", 4);
  /* the real frame, the UI buffer, EDGE, and EDGE again in the place of the UI mask's UIB (gk_po_apply sets it) */
  p->ref[0] = -2; p->ref[1] = -11; p->ref[2] = edge; p->ref[3] = edge;
}

/* returns 1 when the passes are in; note says what happened */
static int gk_sh_apply(struct lp_pipe *lp, char *note, size_t cap) {
  #define AL256(x) (((x) + 255ull) & ~255ull)
  #define AL64K(x) (((x) + 0xffffull) & ~0xffffull)
  #define AL2M(x) (((x) + 0x1fffffull) & ~0x1fffffull)
  static const uint32_t *const CODE[GK_SH_NK] = {GK_SH_EDGES_CODE, GK_SH_RCAS_CODE};
  static const uint32_t *const HIP[GK_SH_NK] = {GK_SH_EDGES_HIP, GK_SH_RCAS_HIP};
  static const uint32_t CODE_SZ[GK_SH_NK] = {sizeof GK_SH_EDGES_CODE, sizeof GK_SH_RCAS_CODE};
  static const uint32_t HIP_N[GK_SH_NK] = {sizeof GK_SH_EDGES_HIP / 4, sizeof GK_SH_RCAS_HIP / 4};
  static const uint32_t RSRC1[GK_SH_NK] = {GK_SH_EDGES_RSRC1, GK_SH_RCAS_RSRC1}, RSRC2[GK_SH_NK] = {GK_SH_EDGES_RSRC2, GK_SH_RCAS_RSRC2};
  int solo0 = -1;                                /* the game-only list's first pass */
  for (uint32_t i = 0; i < lp->npasses && solo0 < 0; i++) if (lp->passes[i].mode == 4) solo0 = (int)i;
  if (!lp->npasses || lp->passes[0].mode != 2 || solo0 < 0) { snprintf(note, cap, "sharpening off (pass list not recognised)"); return 0; }
  if (lp->nkernels + GK_SH_NK > 256 || lp->npasses + 4 > 4096 || lp->table_sz < 0x80) {
    snprintf(note, cap, "sharpening off (pack too large)"); return 0;
  }
  uint64_t off[GK_SH_NK], len = lp->code_len;
  for (int i = 0; i < GK_SH_NK; i++) { off[i] = AL256(len); len = off[i] + CODE_SZ[i]; }
  if (len > lp->off_mark) { snprintf(note, cap, "sharpening off (no room for code: %llu)", (unsigned long long)len); return 0; }
  const uint32_t np = lp->npasses + 4, ni = lp->nimages + 1;
  const uint64_t base = AL2M(lp->total), tsize = AL64K(6ull * np * lp->table_sz), a_edge = base + tsize;
  const uint64_t total = AL2M(a_edge + GK_SH_EDGE_SZ);
  if (total > (192ull << 20) || a_edge - lp->off_images > 0xffffffffull) { snprintf(note, cap, "sharpening off (allocation too large)"); return 0; }
  unsigned char *code = calloc(1, len);
  uint32_t nhip = lp->nhipatch; for (int i = 0; i < GK_SH_NK; i++) nhip += HIP_N[i];
  uint32_t *hip = malloc(nhip * 4);
  struct lp_image *images = malloc(ni * sizeof *images);
  struct lp_pass *passes = malloc(np * sizeof *passes);
  if (!code || !hip || !images || !passes) {
    free(code); free(hip); free(images); free(passes);
    snprintf(note, cap, "sharpening off (out of memory)"); return 0;
  }
  memcpy(code, lp->code, lp->code_len);
  memcpy(hip, lp->hipatch, lp->nhipatch * 4);
  uint32_t n = lp->nhipatch;
  memcpy(g_sh_kernels, lp->kernels, lp->nkernels * sizeof *g_sh_kernels);
  const int k0 = (int)lp->nkernels;
  for (int i = 0; i < GK_SH_NK; i++) {
    memcpy(code + off[i], CODE[i], CODE_SZ[i]);
    for (uint32_t j = 0; j < HIP_N[i]; j++) hip[n++] = (uint32_t)(off[i] / 4) + HIP[i][j];
    g_sh_kernels[k0 + i] = (struct lp_kernel){(uint32_t)off[i], RSRC1[i], RSRC2[i], 16, 16, 1, 0, 0, 0};
  }
  memcpy(images, lp->images, lp->nimages * sizeof *images);
  const int ie = (int)lp->nimages;
  images[ie] = (struct lp_image){(uint32_t)(a_edge - lp->off_images), GK_SH_EDGE_SZ, GK_SH_TX * GK_SH_TY, 256, 22, 0};   /* 256 words a tile */
  uint32_t q = 0;
  for (uint32_t i = 0; i < lp->npasses; i++) {
    if (i == 0 || (int)i == solo0) {
      const uint8_t mode = i == 0 ? 2 : 4;
      gk_sh_pass(&passes[q++], k0 + 0, mode, (int16_t)ie);
      gk_sh_pass(&passes[q++], k0 + 1, mode, (int16_t)ie);
    }
    passes[q++] = lp->passes[i];
  }
  free(g_sh_code); free(g_sh_hip); free(g_sh_images); free(g_sh_passes);
  g_sh_code = code; g_sh_hip = hip; g_sh_images = images; g_sh_passes = passes;
  const uint64_t old_total = lp->total;
  lp->kernels = g_sh_kernels; lp->nkernels += GK_SH_NK;
  lp->code = code; lp->code_len = (uint32_t)len; lp->hipatch = hip; lp->nhipatch = nhip;
  lp->images = images; lp->nimages = ni; lp->passes = passes; lp->npasses = np;
  lp->off_tables = base; lp->total = total;
  g_sh_k0 = k0;
  snprintf(note, cap, "sharpening in (kernels %d-%d, before passes 0 and %d, allocation %llu -> %llu MiB)",
           k0, k0 + GK_SH_NK - 1, solo0, (unsigned long long)(old_total >> 20), (unsigned long long)(total >> 20));
  return 1;
  #undef AL256
  #undef AL64K
  #undef AL2M
}
