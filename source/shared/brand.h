/* Prospero-SK-LSFG branding. The Prospero-SK-LSFG build (GK_MENU) shows its own name in PS5 notifications; the shared sources
 * keep the texts of the profiles they came from ("LPZ Framegen: ...", "gk-lzp-lsfg: ..."), and brand_msg swaps that
 * leading name. Other builds are unchanged. */
#pragma once
#include <stdio.h>
#include <string.h>

#ifdef GK_MENU
#define GK_BRAND "Prospero-SK-LSFG"
#endif

static const char *brand_msg(const char *msg, char *out, size_t cap) {
#ifdef GK_BRAND
  static const char *const OLD[] = {"LPZ Framegen", "gk-lzp-lsfg"};
  for (size_t i = 0; i < sizeof OLD / sizeof OLD[0]; i++) {
    size_t n = strlen(OLD[i]);
    if (!strncmp(msg, OLD[i], n)) { snprintf(out, cap, "%s%s", GK_BRAND, msg + n); return out; }
  }
#else
  (void)out; (void)cap;
#endif
  return msg;
}
