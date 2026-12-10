/* UI mask and scene cuts (GK_POST): five passes added to the private LSFG pack at load, right after the character fix's
 * (or after LSFG's generate pass without it), before the status bar is drawn on the generated frame (gk/post.comp):
 *   - the HUD in the generated frame taken from the real frame B wherever the game's own UI layer has UI (B's or A's);
 *   - on a camera cut (the colour histograms of A and B far apart) the generated frame is A.
 * The UI layer is a 3840x2160 RGBA8 texture of the game's, found by the texture search with the others (main.c ext_scan,
 * slot 7: -27, by the signature of its descriptor, as ps5-mvfg documents it: github.com/Swordpdf/ps5-mvfg, GPL-3.0) and read through the game's own descriptor; not found, it reads as empty and nothing changes.
 *
 * What changes in the pipe (nothing in the pack file):
 *   code      the five kernels after the others'
 *   tables    moved past the end of the GPU allocation again, sized for the five passes more
 *   images    UIB: control words, the histograms, two 1-bit masks of 4x4 blocks (B's, A's) and their tile flags: 144 KiB
 * Switches (read at load, /data/lpz/switches/): no-ui-mask, no-scene-cuts (both off: the passes are not added),
 * ui-mask-debug (tints what they change: cyan the HUD from B, magenta a frame replaced on a cut).
 * Included by lsfg_build.h in the private-pack (NO_LSFG) build, after gk_sharp.h. */
#pragma once
#include <unistd.h>
#include "gk_post_kernels.h"

#define GK_PO_NOUI_FLAG "/data/lpz/switches/no-ui-mask"
#define GK_PO_NOCUT_FLAG "/data/lpz/switches/no-scene-cuts"
#define GK_PO_DEBUG_FLAG "/data/lpz/switches/ui-mask-debug"
#define GK_PO_NK 5
#define GK_PO_NG_CUT 1024                        /* post.comp PASS 4 NG */
#define GK_PO_WORDS (256u + 2u * 30u * 540u + 2u * 30u * 68u)   /* post.comp: control, histograms, block masks, tile flags */
#define GK_PO_SZ (GK_PO_WORDS * 4u)
static struct lp_kernel g_po_kernels[256];
static struct lp_image *g_po_images;
static struct lp_pass *g_po_passes;
static unsigned char *g_po_code;
static uint32_t *g_po_hip;
static int g_po_k0 = -1, g_po_img = -1;          /* the first kernel and UIB's image index once the passes are in */
static uint32_t g_po_en;                         /* post.comp u[3]: bit 0 UI mask, 1 cuts, 2 debug */
static int gk_po_is_pass(const struct lp_pass *p) { return g_po_k0 >= 0 && p->k >= (uint32_t)g_po_k0 && p->k < (uint32_t)g_po_k0 + GK_PO_NK; }

static void gk_po_pass(struct lp_pass *p, int k, uint16_t gx, uint16_t gy, const char *types, const int16_t *refs) {
  memset(p, 0, sizeof *p);
  p->k = (uint8_t)k; p->mode = 2; p->nbind = (uint8_t)strlen(types); p->gx = gx; p->gy = gy;
  memcpy(p->type, types, p->nbind);
  for (int j = 0; j < p->nbind; j++) p->ref[j] = refs[j];
}

/* returns 1 when the passes are in; note says what happened */
static int gk_po_apply(struct lp_pipe *lp, char *note, size_t cap) {
  #define AL256(x) (((x) + 255ull) & ~255ull)
  #define AL64K(x) (((x) + 0xffffull) & ~0xffffull)
  #define AL2M(x) (((x) + 0x1fffffull) & ~0x1fffffull)
  #define PO5(s) {GK_PO_BITS##s, GK_PO_HIST##s, GK_PO_DECIDE##s, GK_PO_APPLY##s, GK_PO_CUT##s}
  #define PO5Z(s, d) {sizeof GK_PO_BITS##s / d, sizeof GK_PO_HIST##s / d, sizeof GK_PO_DECIDE##s / d, sizeof GK_PO_APPLY##s / d, sizeof GK_PO_CUT##s / d}
  static const uint32_t *const CODE[GK_PO_NK] = PO5(_CODE), *const HIP[GK_PO_NK] = PO5(_HIP);
  static const uint32_t CODE_SZ[GK_PO_NK] = PO5Z(_CODE, 1), HIP_N[GK_PO_NK] = PO5Z(_HIP, 4);
  static const uint32_t RSRC1[GK_PO_NK] = PO5(_RSRC1), RSRC2[GK_PO_NK] = PO5(_RSRC2);
  static const uint32_t LX[GK_PO_NK] = {32, 8, 8, 8, 8}, LY[GK_PO_NK] = {8, 8, 8, 8, 8};
  #undef PO5
  #undef PO5Z
  g_po_en = (access(GK_PO_NOUI_FLAG, F_OK) ? 1u : 0u) | (access(GK_PO_NOCUT_FLAG, F_OK) ? 2u : 0u) |
            (access(GK_PO_DEBUG_FLAG, F_OK) ? 0u : 4u);
  if (!(g_po_en & 3u)) { snprintf(note, cap, "UI mask and scene cuts off (switch files)"); return 0; }
  /* after the generate pass (the first writer of the generated frame) and the character fix's passes right after it */
  int at = -1;
  for (uint32_t i = 0; i < lp->npasses && at < 0; i++) {
    const struct lp_pass *p = &lp->passes[i];
    for (int j = 0; j < p->nbind; j++) if (p->type[j] == 'I' && p->ref[j] == -3) at = (int)i;
  }
  if (at < 0 || lp->passes[at].mode != 2) { snprintf(note, cap, "UI mask and scene cuts off (generate pass not recognised)"); return 0; }
#ifdef GK_CHARFIX
  while ((uint32_t)at + 1 < lp->npasses && gk_cf_is_pass(&lp->passes[at + 1])) at++;
#endif
  if (lp->nkernels + GK_PO_NK > 256 || lp->npasses + GK_PO_NK > 4096 || lp->table_sz < 0x80) {
    snprintf(note, cap, "UI mask and scene cuts off (pack too large)"); return 0;
  }
  uint64_t off[GK_PO_NK], len = lp->code_len;
  for (int i = 0; i < GK_PO_NK; i++) { off[i] = AL256(len); len = off[i] + CODE_SZ[i]; }
  if (len > lp->off_mark) { snprintf(note, cap, "UI mask and scene cuts off (no room for code: %llu)", (unsigned long long)len); return 0; }
  const uint32_t np = lp->npasses + GK_PO_NK, ni = lp->nimages + 1;
  const uint64_t base = AL2M(lp->total), tsize = AL64K(6ull * np * lp->table_sz), a_uib = base + tsize;
  const uint64_t total = AL2M(a_uib + GK_PO_SZ);
  if (total > (192ull << 20) || a_uib - lp->off_images > 0xffffffffull) { snprintf(note, cap, "UI mask and scene cuts off (allocation too large)"); return 0; }
  unsigned char *code = calloc(1, len);
  uint32_t nhip = lp->nhipatch; for (int i = 0; i < GK_PO_NK; i++) nhip += HIP_N[i];
  uint32_t *hip = malloc(nhip * 4);
  struct lp_image *images = malloc(ni * sizeof *images);
  struct lp_pass *passes = malloc(np * sizeof *passes);
  if (!code || !hip || !images || !passes) {
    free(code); free(hip); free(images); free(passes);
    snprintf(note, cap, "UI mask and scene cuts off (out of memory)"); return 0;
  }
  memcpy(code, lp->code, lp->code_len);
  memcpy(hip, lp->hipatch, lp->nhipatch * 4);
  uint32_t n = lp->nhipatch;
  memcpy(g_po_kernels, lp->kernels, lp->nkernels * sizeof *g_po_kernels);
  const int k0 = (int)lp->nkernels;
  for (int i = 0; i < GK_PO_NK; i++) {
    memcpy(code + off[i], CODE[i], CODE_SZ[i]);
    for (uint32_t j = 0; j < HIP_N[i]; j++) hip[n++] = (uint32_t)(off[i] / 4) + HIP[i][j];
    g_po_kernels[k0 + i] = (struct lp_kernel){(uint32_t)off[i], RSRC1[i], RSRC2[i], LX[i], LY[i], 1, 0, 0, 0};
  }
  memcpy(images, lp->images, lp->nimages * sizeof *images);
  const int iu = (int)lp->nimages;
  images[iu] = (struct lp_image){(uint32_t)(a_uib - lp->off_images), GK_PO_SZ, 256, (GK_PO_WORDS + 255) / 256, 22, 0};
  const int16_t U = (int16_t)iu;
  const int16_t r_bits[] = {U, -27}, r_hist[] = {U, -1, -2}, r_dec[] = {U}, r_apply[] = {U, -2, -3}, r_cut[] = {U, -1, -3};
  uint32_t q = 0;
  for (uint32_t i = 0; i < lp->npasses; i++) {
    passes[q++] = lp->passes[i];
#ifdef GK_SHARP
    if (gk_sh_is_pass(&lp->passes[i]) && lp->passes[i].nbind == 4) passes[q - 1].ref[3] = U;   /* it reads the masks */
#endif
    if ((int)i != at) continue;
    gk_po_pass(&passes[q++], k0 + 0, 960 / 32, 68, "BT", r_bits);           /* a thread a 4x4 block, a group a tile */
    gk_po_pass(&passes[q++], k0 + 1, 128 / 8, 72 / 8, "BTT", r_hist);       /* 128 x 72 samples */
    gk_po_pass(&passes[q++], k0 + 2, 1, 1, "B", r_dec);
    gk_po_pass(&passes[q++], k0 + 3, 960 / 8, 68, "BII", r_apply);          /* a group 8x8 blocks */
    gk_po_pass(&passes[q++], k0 + 4, GK_PO_NG_CUT, 1, "BII", r_cut);
  }
  free(g_po_code); free(g_po_hip); free(g_po_images); free(g_po_passes);
  g_po_code = code; g_po_hip = hip; g_po_images = images; g_po_passes = passes;
  const uint64_t old_total = lp->total;
  lp->kernels = g_po_kernels; lp->nkernels += GK_PO_NK;
  lp->code = code; lp->code_len = (uint32_t)len; lp->hipatch = hip; lp->nhipatch = nhip;
  lp->images = images; lp->nimages = ni; lp->passes = passes; lp->npasses = np;
  lp->off_tables = base; lp->total = total;
  g_po_k0 = k0; g_po_img = iu;
  snprintf(note, cap, "UI mask %s, scene cuts %s%s (kernels %d-%d, after pass %d, allocation %llu -> %llu MiB)",
           g_po_en & 1u ? "on" : "off", g_po_en & 2u ? "on" : "off", g_po_en & 4u ? ", debug tint" : "",
           k0, k0 + GK_PO_NK - 1, at, (unsigned long long)(old_total >> 20), (unsigned long long)(total >> 20));
  return 1;
  #undef AL256
  #undef AL64K
  #undef AL2M
}
