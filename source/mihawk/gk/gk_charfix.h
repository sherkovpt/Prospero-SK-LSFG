/* Character fix (GK_CHARFIX): seven passes appended to the private LSFG pack at load, right after LSFG's generate pass
 * (the first pass that writes the generated frame, -3), before the status bar and the menu are drawn on it. They take
 * the player from the real frame inside her outline and replace the pixels LSFG invented around her head, with the
 * game's own depth and motion vectors (gk/charfix.comp, after LPZ Framegen's Guard and ps5-mvfg's head fix).
 *
 * What changes in the pipe (nothing in the pack file, so players keep the pack they built):
 *   code      the seven kernels after the pack's code (and the gk theme's), in the space before the old descriptor tables
 *   tables    moved past the end of the GPU allocation: the pack's table area is sized for its own pass count (64 KiB
 *             steps) and has no room for seven more passes
 *   images    EXTB (64 uints: drawn area, depth content, her reference depth; from the injector the render size in
 *             e[12], e[13] and the switches in e[14], e[15])
 *             the block mask (2 x 288 x 162 uints), the per-pixel records (1920 x 1080 x 2 uints) and our copy of the
 *             previous frame's depth (1920 x 1080 half floats), after the tables
 *   total     the allocation grows by the tables and the four images (about 21 MiB)
 * The textures (-20 vectors, -21 depth, -26 the other depth candidate) are the ones the injector already finds for the
 * gameplay test. Every pass returns before reading them when e[15] is 0 (menu: Character fix off), or when the vector
 * texture is missing or larger than 2304x1296 (push EW = 0 or too large).
 * Included by lsfg_build.h in the private-pack (NO_LSFG) build, after gk_theme.h. */
#pragma once
#include "gk_charfix_kernels.h"

#define GK_CF_DEBUG_FLAG "/data/lpz/switches/charfix-debug"   /* tints what the fix changed: green her, magenta around */
/* the centre window the mask looks for her in (charfix.comp pass 2), in 1/1000 of the screen: a text file with
 * "left right top bottom", e.g. "250 750 0 800"; "0 1000 0 1000" is the whole screen (as v0.1.6). Read at every push.
 * The default stops at 80 % of the height: the subtitles at the bottom have no depth or vectors of their own, so in
 * conversations (the people large and near the centre) the fix took them for part of a person and they shook and
 * ghosted. With the 48 px margin the fix still reaches about 84 %; the head never comes that low. */
#define GK_CF_WIN_FILE "/data/lpz/switches/charfix-window"
#define GK_CF_WIN_DEFAULT {250, 750, 0, 800}
#define GK_CF_E_WIN 26                                           /* e[26..29] */
#define GK_CF_NPASS 7
#define GK_CF_E_RW 12
#define GK_CF_E_DBG 14
#define GK_CF_E_ON 15
/* passes 4-6 (records, fix, save) walk the box around the grown mask with this many 8x8 groups in one row
 * (charfix.comp NG_REC, NG_FIX, NG_SAVE): with nobody near the centre the box is empty and they end at once */
#define GK_CF_NG_REC 512
#define GK_CF_NG_FIX 1024
#define GK_CF_NG_SAVE 256
static struct lp_kernel g_cf_kernels[256];
static struct lp_image *g_cf_images;
static struct lp_pass *g_cf_passes;
static unsigned char *g_cf_code;
static uint32_t *g_cf_hip;
static int g_cf_extb = -1, g_cf_mask = -1;     /* image indices once the passes are in */
static int g_cf_k0 = -1;                       /* the first of the fix's kernels (its passes use k0 .. k0 + GK_CF_NPASS - 1) */
static int gk_cf_is_pass(const struct lp_pass *p) { return g_cf_k0 >= 0 && p->k >= (uint32_t)g_cf_k0 && p->k < (uint32_t)g_cf_k0 + GK_CF_NPASS; }

static int gk_cf_find_generate(const struct lp_pipe *lp) {
  for (uint32_t i = 0; i < lp->npasses; i++) {
    const struct lp_pass *p = &lp->passes[i];
    int writes_gen = 0, prev = 0, cur = 0;
    for (int j = 0; j < p->nbind; j++) {
      writes_gen |= p->type[j] == 'I' && p->ref[j] == -3;
      prev |= p->type[j] == 'T' && p->ref[j] == -1;
      cur |= p->type[j] == 'T' && p->ref[j] == -2;
    }
    if (writes_gen) return prev && cur && p->mode == 2 ? (int)i : -1;   /* the first writer must be LSFG's generate */
  }
  return -1;
}

static void gk_cf_pass(struct lp_pass *p, int k, uint16_t gx, uint16_t gy, const char *types, const int16_t *refs) {
  memset(p, 0, sizeof *p);
  p->k = (uint8_t)k; p->mode = 2; p->nbind = (uint8_t)strlen(types); p->gx = gx; p->gy = gy;
  memcpy(p->type, types, p->nbind);
  for (int j = 0; j < p->nbind; j++) p->ref[j] = refs[j];
  p->push[0] = 0xEEEE0001u; p->push[1] = 0xEEEE0002u;    /* the game texture's size, filled in by lp_build_stream */
}

/* returns 1 when the passes are in; note says what happened */
static int gk_cf_apply(struct lp_pipe *lp, char *note, size_t cap) {
  #define AL256(x) (((x) + 255ull) & ~255ull)
  #define AL64K(x) (((x) + 0xffffull) & ~0xffffull)
  #define AL2M(x) (((x) + 0x1fffffull) & ~0x1fffffull)
  #define CF7(s) {GK_CF_CLEAR##s, GK_CF_EXT##s, GK_CF_MASK##s, GK_CF_GROW##s, GK_CF_REC##s, GK_CF_FIX##s, GK_CF_SAVE##s}
  #define CF7Z(s, d) {sizeof GK_CF_CLEAR##s / d, sizeof GK_CF_EXT##s / d, sizeof GK_CF_MASK##s / d, sizeof GK_CF_GROW##s / d, sizeof GK_CF_REC##s / d, sizeof GK_CF_FIX##s / d, sizeof GK_CF_SAVE##s / d}
  static const uint32_t *const CODE[GK_CF_NPASS] = CF7(_CODE), *const HIP[GK_CF_NPASS] = CF7(_HIP);
  static const uint32_t CODE_SZ[GK_CF_NPASS] = CF7Z(_CODE, 1), HIP_N[GK_CF_NPASS] = CF7Z(_HIP, 4);
  static const uint32_t RSRC1[GK_CF_NPASS] = CF7(_RSRC1), RSRC2[GK_CF_NPASS] = CF7(_RSRC2);
  #undef CF7
  #undef CF7Z
  const int gi = gk_cf_find_generate(lp);
  if (gi < 0) { snprintf(note, cap, "character fix off (generate pass not recognised)"); return 0; }
  if (lp->nkernels + GK_CF_NPASS > 256 || lp->npasses + GK_CF_NPASS > 4096 || lp->table_sz < 0x180) {
    snprintf(note, cap, "character fix off (pack too large)"); return 0;
  }
  /* code: after the pack's (and the gk theme's) code; the old table area is free once the tables move */
  uint64_t off[GK_CF_NPASS], len = lp->code_len;
  for (int i = 0; i < GK_CF_NPASS; i++) { off[i] = AL256(len); len = off[i] + CODE_SZ[i]; }
  if (len > lp->off_mark) { snprintf(note, cap, "character fix off (no room for code: %llu)", (unsigned long long)len); return 0; }
  /* new GPU memory past the old end: tables, EXTB, mask, the records (one uint a render pixel, stride 2304) and our copy
   * of the previous frame's depth (the same size) */
  const uint32_t np = lp->npasses + GK_CF_NPASS, ni = lp->nimages + 4;
  const uint64_t base = AL2M(lp->total), tsize = AL64K(6ull * np * lp->table_sz);
  const uint64_t a_extb = base + tsize, a_mask = a_extb + 0x10000, mask_sz = 0x60000;   /* 2 x 288 x 162 x 4 = 373248 */
  const uint64_t rec_sz = 1920ull * 1080ull * 8ull, pd_sz = 1920ull * 1080ull * 2ull, a_rec = AL64K(a_mask + mask_sz), a_pd = AL64K(a_rec + rec_sz);
  const uint64_t total = AL2M(a_pd + pd_sz);
  if (total > (192ull << 20) || a_extb - lp->off_images > 0xffffffffull) { snprintf(note, cap, "character fix off (allocation too large)"); return 0; }
  unsigned char *code = calloc(1, len);
  uint32_t nhip = lp->nhipatch; for (int i = 0; i < GK_CF_NPASS; i++) nhip += HIP_N[i];
  uint32_t *hip = malloc(nhip * 4);
  struct lp_image *images = malloc(ni * sizeof *images);
  struct lp_pass *passes = malloc(np * sizeof *passes);
  if (!code || !hip || !images || !passes) {
    free(code); free(hip); free(images); free(passes);
    snprintf(note, cap, "character fix off (out of memory)"); return 0;
  }
  memcpy(code, lp->code, lp->code_len);
  memcpy(hip, lp->hipatch, lp->nhipatch * 4);
  uint32_t n = lp->nhipatch;
  memcpy(g_cf_kernels, lp->kernels, lp->nkernels * sizeof *g_cf_kernels);
  const int k0 = (int)lp->nkernels;
  for (int i = 0; i < GK_CF_NPASS; i++) {
    memcpy(code + off[i], CODE[i], CODE_SZ[i]);
    for (uint32_t j = 0; j < HIP_N[i]; j++) hip[n++] = (uint32_t)(off[i] / 4) + HIP[i][j];
    g_cf_kernels[k0 + i] = (struct lp_kernel){(uint32_t)off[i], RSRC1[i], RSRC2[i], 8, 8, 1, 2, 0, 0};
  }
  memcpy(images, lp->images, lp->nimages * sizeof *images);
  const int ie = (int)lp->nimages, im = ie + 1, ir = ie + 2, ip = ie + 3;
  images[ie] = (struct lp_image){(uint32_t)(a_extb - lp->off_images), 0x10000, 64, 1, 22, 0};   /* found as EXTB by main.c */
  images[im] = (struct lp_image){(uint32_t)(a_mask - lp->off_images), (uint32_t)mask_sz, 288, 324, 22, 0};
  images[ir] = (struct lp_image){(uint32_t)(a_rec - lp->off_images), (uint32_t)rec_sz, 3840, 1080, 22, 0};   /* two uints a render pixel */
  images[ip] = (struct lp_image){(uint32_t)(a_pd - lp->off_images), (uint32_t)pd_sz, 960, 1080, 22, 0};
  /* passes: the pack's, with ours right after the generate pass (gk/charfix.comp: clear, ext, mask, grow, records, fix,
   * save the depth for the next frame) */
  const int16_t E = (int16_t)ie, M = (int16_t)im, R = (int16_t)ir, P = (int16_t)ip;
  const int16_t r_clear[] = {E}, r_ext[] = {-20, -21, -26, E}, r_mask[] = {-21, E, M}, r_grow[] = {E, M},
                r_rec[] = {-20, -21, E, M, R, P}, r_fix[] = {2, -1, -2, E, M, R, -3}, r_save[] = {-21, E, M, P};   /* fix: sampler 2 = bilinear, clamped */
  const uint16_t BX = (288 + 7) / 8, BY = (162 + 7) / 8;
  uint32_t q = 0;
  for (uint32_t i = 0; i < lp->npasses; i++) {
    passes[q++] = lp->passes[i];
    if ((int)i != gi) continue;
    gk_cf_pass(&passes[q++], k0 + 0, 1, 1, "B", r_clear);
    gk_cf_pass(&passes[q++], k0 + 1, BX, BY, "TTTB", r_ext);   /* one 8x8 render block per invocation */
    gk_cf_pass(&passes[q++], k0 + 2, BX, BY, "TBB", r_mask);
    gk_cf_pass(&passes[q++], k0 + 3, BX, BY, "BB", r_grow);
    gk_cf_pass(&passes[q++], k0 + 4, GK_CF_NG_REC, 1, "TTBBBB", r_rec);    /* the box: one render pixel per invocation */
    gk_cf_pass(&passes[q++], k0 + 5, GK_CF_NG_FIX, 1, "PTTBBBI", r_fix);   /* the box in display pixels */
    gk_cf_pass(&passes[q++], k0 + 6, GK_CF_NG_SAVE, 1, "TBBB", r_save);    /* the box: two pixels per invocation */
  }
  free(g_cf_code); free(g_cf_hip); free(g_cf_images); free(g_cf_passes);
  g_cf_code = code; g_cf_hip = hip; g_cf_images = images; g_cf_passes = passes;
  const uint64_t old_total = lp->total, old_tables = lp->off_tables;
  lp->kernels = g_cf_kernels; lp->nkernels += GK_CF_NPASS;
  lp->code = code; lp->code_len = (uint32_t)len; lp->hipatch = hip; lp->nhipatch = nhip;
  lp->images = images; lp->nimages = ni; lp->passes = passes; lp->npasses = np;
  lp->off_tables = base; lp->total = total; lp->cf = 1;
  g_cf_extb = ie; g_cf_mask = im; g_cf_k0 = (int)k0;
  snprintf(note, cap, "character fix in after pass %d (kernels %d-%d, tables %#llx -> %#llx, allocation %llu -> %llu MiB)",
           gi, k0, k0 + GK_CF_NPASS - 1, (unsigned long long)old_tables, (unsigned long long)base,
           (unsigned long long)(old_total >> 20), (unsigned long long)(total >> 20));
  return 1;
  #undef AL256
  #undef AL64K
  #undef AL2M
}
