/* Prospero-SK-LSFG branding. The Prospero-SK-LSFG build (GK_MENU) shows its own name in PS5 notifications; the shared
 * sources keep the texts of the profiles they came from ("LPZ Framegen: ...", "gk-lzp-lsfg: ..."), and brand_msg swaps
 * that leading name. It also gives the notifications an icon: the launcher writes the PNG it embeds (assets/
 * notify-icon.png) to GK_ICON_FILE, and brand_icon_json adds it to the notification's viewData, in the format of the
 * payload SDK's notify sample and etaHEN. Without the file the notification has no icon. Other builds are unchanged. */
#pragma once
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#ifdef GK_MENU
#define GK_BRAND "Prospero-SK-LSFG"
#define GK_ICON_FILE "/user/data/lpz/prospero-sk-lsfg.png"   /* the path ShellUI opens; /data is /user/data */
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

/* the viewData "icon" member (with its trailing comma), or "" when there is no icon file */
static const char *brand_icon_json(void) {
#ifdef GK_ICON_FILE
  if (!access(GK_ICON_FILE, R_OK))
    return "\"icon\":{\"type\":\"Url\",\"parameters\":{\"url\":\"" GK_ICON_FILE "\"}},";
#endif
  return "";
}

#ifdef GK_ICON_FILE
/* write the embedded icon to GK_ICON_FILE unless the same bytes are already there; returns 1 when the file is in place */
__attribute__((unused)) static int brand_icon_install(const unsigned char *png, size_t len) {
  FILE *f = fopen(GK_ICON_FILE, "rb");
  if (f) {
    unsigned char buf[4096]; size_t off = 0, n; int same = 1;
    while (same && (n = fread(buf, 1, sizeof buf, f)) > 0) {
      if (off + n > len || memcmp(buf, png + off, n)) same = 0;
      off += n;
    }
    fclose(f);
    if (same && off == len) return 1;
  }
  f = fopen(GK_ICON_FILE ".tmp", "wb");
  if (!f) return 0;
  int ok = fwrite(png, 1, len, f) == len;
  ok &= fclose(f) == 0;
  return ok && rename(GK_ICON_FILE ".tmp", GK_ICON_FILE) == 0;
}
#endif
