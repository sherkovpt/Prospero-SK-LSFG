/* gk in-game menu (GK_MENU) - an overlay menu for the headless LSFG profile, drawn by the 'menu' kernel already in the
 * private LSFG pack (lsfg/mklsfg.py: a 44x16 text panel in the middle of the 4K frame) and the FPS counter ('overlay'
 * kernel, top left). Controller: the game's scePadReadState import is pointed at mh_pad (blob.c), which records the
 * buttons and hands the game an idle pad while the menu is open or the shortcut is held.
 *
 *   L1 + R1 + Touchpad (hold 0.4 s)  open / close
 *   L1 + R1 + Options  (hold 0.4 s)  frame generation on / off
 *   Up / Down select, Left / Right / Cross change, Circle back / close.
 *
 * Pages: Main (frame generation, frame-rate target, FPS lock, FPS counter, character fix, game patches), Game patches (built-in
 * switches), XML patches (every entry boot3 found, switched with /data/lpz/switches/xml-<id>). The frame-rate target
 * and the game patches apply at the next game launch, after a cold reboot in this one-session build; the FPS lock
 * applies at once (it holds the game at this session's target, see mh_pace in blob.c).
 * The panel and the status bar (the "Status bar" setting, fps_counter in gk-menu.txt) are drawn by gk/menu_gk.comp and gk/overlay_gk.comp
 * (gk/gk_theme.h); gk_bar_update writes the bar's text. Included by main.c after menu_logic.h (reuses its g_set, g_ui, ui_line,
 * ui_item, ui_action, apply_live, ui_push and g_menu_open). */
#pragma once
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <ctype.h>
#include <strings.h>
#include "../shared/gk_patches_cfg.h"
int sceKernelGetCpuTemperature(int *);
int sceKernelGetSocSensorTemperature(int, int *);

#if defined(GK_CLOSE_DRAIN) && defined(LPZ_HEADLESS)
#error GK_MENU needs mh_pad in the blob (blob.c leaves it out for GK_CLOSE_DRAIN + LPZ_HEADLESS)
#endif

#define GK_MENU_CFG "/data/lpz/gk-menu.txt"
#define GK_C_MENU 5   /* COMBOS[]: L1+R1+Touchpad */
#define GK_C_FG   6   /* COMBOS[]: L1+R1+Options */

/* ---- persistent menu settings ---- */
static int g_gk_lock;                       /* FPS lock (gk-menu.txt fps_lock) */
static const char *const GK_SHARP_NAME[4] = {"Off", "Low", "Medium", "High"};
static const char *const GK_COLOUR_NAME[4] = {"Off", "Subtle", "Vivid", "Cinema"};
static void gk_settings_load(FILE *log) {
  g_set.fg = 1; g_set.fps = 0; g_set.c_menu = GK_C_MENU; g_set.c_fg = GK_C_FG; g_gk_lock = 0; g_cf_on = 1; g_sharp = 0; g_colour = 0; g_hud_on = 1; g_cuts_on = 1;
  FILE *c = fopen(GK_MENU_CFG, "r");
  if (c) {
    char l[64]; int v;
    while (fgets(l, sizeof l, c)) {
      if (cfg_int(l, "frame_gen", &v)) g_set.fg = v != 0;
      if (cfg_int(l, "fps_counter", &v)) g_set.fps = v != 0;
      if (cfg_int(l, "fps_lock", &v)) g_gk_lock = v != 0;
      if (cfg_int(l, "char_fix", &v)) g_cf_on = v != 0;
      if (cfg_int(l, "sharpness", &v) && v >= 0 && v <= 3) g_sharp = v;
      if (cfg_int(l, "colour", &v) && v >= 0 && v <= 3) g_colour = v;
      if (cfg_int(l, "hud_mask", &v)) g_hud_on = v != 0;
      if (cfg_int(l, "scene_cuts", &v)) g_cuts_on = v != 0;
    }
    fclose(c);
  }
  if (log) fprintf(log, "gk menu: frame_gen=%d fps_counter=%d fps_lock=%d char_fix=%d sharpness=%d colour=%d hud_mask=%d scene_cuts=%d (L1+R1+Touchpad opens the menu)\n",
                   g_set.fg, g_set.fps, g_gk_lock, g_cf_on, g_sharp, g_colour, g_hud_on, g_cuts_on);
}
static void gk_settings_save(void) {
  FILE *c = fopen(GK_MENU_CFG ".tmp", "w");
  if (!c) return;
  fprintf(c, "frame_gen=%d\nfps_counter=%d\nfps_lock=%d\nchar_fix=%d\nsharpness=%d\ncolour=%d\nhud_mask=%d\nscene_cuts=%d\n", g_set.fg, g_set.fps, g_gk_lock, g_cf_on, g_sharp, g_colour, g_hud_on, g_cuts_on);
  fflush(c); fsync(fileno(c));             /* on disk before a cold reboot */
  fclose(c);
  rename(GK_MENU_CFG ".tmp", GK_MENU_CFG);
}

/* ---- the XML list boot3 wrote at this launch ---- */
#define GK_XML_MAX 64
struct gk_xml { uint32_t id; char state[12], name[96], note[256], why[96]; int on; };
static struct gk_xml g_xml[GK_XML_MAX];
static int g_nxml, g_xml_dirty;
static int gk_flag_on(uint32_t id) {
  char p[64]; struct stat st; snprintf(p, sizeof p, GK_XML_FLAG "%08x", id);
  return stat(p, &st) == 0;
}
static int gk_flag_set(uint32_t id, int on) {
  char p[64]; snprintf(p, sizeof p, GK_XML_FLAG "%08x", id);
  if (!on) return remove(p) == 0 || !gk_flag_on(id);
  mkdir(GK_XML_SWDIR, 0777);
  FILE *f = fopen(p, "w"); if (!f) return 0;
  fclose(f); return 1;
}
/* field i of a tab-separated line, cut to fit */
static void gk_field(const char *l, int i, char *out, size_t cap) {
  while (i-- > 0) { l = strchr(l, '\t'); if (!l) { out[0] = 0; return; } l++; }
  size_t n = 0;
  while (l[n] && l[n] != '\t' && l[n] != '\n' && l[n] != '\r') n++;
  if (n >= cap) n = cap - 1;
  memcpy(out, l, n); out[n] = 0;
}
static void gk_xml_load(FILE *log) {
  g_nxml = 0;
  FILE *f = fopen(GK_XML_LIST, "r");
  if (!f) { if (log) fprintf(log, "gk menu: no %s (boot3 found no XML patches)\n", GK_XML_LIST); return; }
  char l[1024];
  while (g_nxml < GK_XML_MAX && fgets(l, sizeof l, f)) {
    if (l[0] == '#' || l[0] == '\n') continue;
    struct gk_xml *x = &g_xml[g_nxml];
    char id[12]; gk_field(l, 0, id, sizeof id);
    char *e = NULL; unsigned long v = strtoul(id, &e, 16);
    if (!e || e == id) continue;
    x->id = (uint32_t)v;
    gk_field(l, 1, x->state, sizeof x->state);
    gk_field(l, 3, x->name, sizeof x->name);
    gk_field(l, 4, x->note, sizeof x->note);
    gk_field(l, 5, x->why, sizeof x->why);
    x->on = gk_flag_on(x->id);
    g_nxml++;
  }
  fclose(f);
  if (log) fprintf(log, "gk menu: %d XML entr%s listed\n", g_nxml, g_nxml == 1 ? "y" : "ies");
}
/* Patches that must not be on together, read from their notes (the XML Note attribute), as patch authors write them:
 *   "Use this OR <name>, not both"     -> conflicts with the entry called <name> (either way round)
 *   "only one <word> ..." (any case)   -> conflicts with every other entry whose note says "only one <word>"
 * e.g. 60 FPS / 40 FPS, 1080p / 720p, the PS5 Pro presets, the Ultrawide patches. */
static const char *gk_ifind(const char *h, const char *n) {
  for (size_t k = strlen(n); *h; h++) if (!strncasecmp(h, n, k)) return h;
  return NULL;
}
static int gk_xml_or_name(const struct gk_xml *x, char *out, size_t cap) {   /* <name> of "this OR <name>, not both" */
  const char *a = gk_ifind(x->note, "this or "); if (!a) return 0;
  a += 8;
  const char *b = gk_ifind(a, ", not both"); if (!b || b == a) return 0;
  size_t n = (size_t)(b - a); if (n >= cap) n = cap - 1;
  memcpy(out, a, n); out[n] = 0; return 1;
}
static int gk_xml_one_of(const struct gk_xml *x, char *out, size_t cap) {    /* <word> of "only one <word>" */
  const char *a = gk_ifind(x->note, "only one "); if (!a) return 0;
  a += 9;
  size_t n = 0; while (a[n] && a[n] != ' ' && a[n] != '.' && a[n] != ',' && n < cap - 1) n++;
  if (!n) return 0;
  for (size_t i = 0; i < n; i++) out[i] = (char)tolower((unsigned char)a[i]);
  out[n] = 0; return 1;
}
static int gk_xml_conflict(int i, int j) {
  if (i == j) return 0;
  char p[96], q[96];
  if (gk_xml_or_name(&g_xml[i], p, sizeof p) && !strcasecmp(p, g_xml[j].name)) return 1;
  if (gk_xml_or_name(&g_xml[j], p, sizeof p) && !strcasecmp(p, g_xml[i].name)) return 1;
  return gk_xml_one_of(&g_xml[i], p, sizeof p) && gk_xml_one_of(&g_xml[j], q, sizeof q) && !strcmp(p, q);
}
/* the first entry switched on that conflicts with entry i, or -1 */
static int gk_xml_clash(int i) {
  for (int j = 0; j < g_nxml; j++) if (g_xml[j].on && strcmp(g_xml[j].state, "na") && gk_xml_conflict(i, j)) return j;
  return -1;
}
/* word-wrap s into lines of at most w characters; returns the number of lines written (at most nl); the last ends in
 * ".." when the text does not fit */
static int gk_wrap(const char *s, int w, char out[][MH_UI_COLS + 1], int nl) {
  int k = 0;
  while (*s && k < nl) {
    while (*s == ' ') s++;
    int n = (int)strlen(s);
    if (n <= w) { snprintf(out[k++], MH_UI_COLS + 1, "%s", s); break; }
    if (k == nl - 1) { int c = w - 2; while (c > w / 2 && s[c] != ' ') c--; snprintf(out[k++], MH_UI_COLS + 1, "%.*s..", c, s); break; }
    int c = w; while (c > 0 && s[c] != ' ') c--;
    if (c == 0) c = w;
    snprintf(out[k++], MH_UI_COLS + 1, "%.*s", c, s);
    s += c;
  }
  return k;
}

/* ---- pages ---- */
enum { GP_MAIN, GP_PATCHES, GP_XML, GP_PICTURE };
enum { GM_FG, GM_RATE, GM_LOCK, GM_FPS, GM_CF, GM_PICTURE, GM_PATCHES, GM_CLOSE, GM_N };
enum { GI_SHARP, GI_COLOUR, GI_HUD, GI_CUTS, GI_BACK, GI_N };
enum { GQ_MB, GQ_WEATHER, GQ_PERF, GQ_XMLON, GQ_XML, GQ_BACK, GQ_N };
#define GK_XML_ROWS 7                       /* rows 3..9; 10: state, 11-12: the note */
static struct gk_patch_cfg g_pcfg, g_pcfg_boot;
static int g_xml_top;                       /* first entry shown */

/* ---- FPS lock: this session's target (what boot3 applied at launch) in rdtsc ticks per real frame ---- */
static double g_gk_tsc_mhz;
static uint64_t gk_rdtsc(void) { uint32_t lo, hi; __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi)); return ((uint64_t)hi << 32) | lo; }
static int gk_session_fps(void) { return gk_target_ok(g_pcfg_boot.target_fps) ? g_pcfg_boot.target_fps : 40; }
/* the lock exists for 30 / 60 and 50 / 100; 40 / 80 always runs uncapped (40+), as in v0.9 */
static int gk_lock_allowed(int fps) { return fps != 40; }
static int gk_lock_active(void) { return g_gk_lock && gk_lock_allowed(gk_session_fps()); }
static uint64_t gk_pace_ticks(void) {
  if (!gk_lock_active() || g_gk_tsc_mhz < 1.0) return 0;
  return (uint64_t)(g_gk_tsc_mhz * 1e6 / gk_session_fps());
}
static void gk_pace_push(pid_t pid) {
  uint64_t t = gk_pace_ticks();
  kernel_proc_copyin(pid, &t, MH_STATE_ADDR + __builtin_offsetof(struct mh_state, pace_ticks), sizeof t);
}

/* ---- value colours (gk/menu_gk.comp): per row, the column where the value starts and its colour ---- */
enum { GV_NONE, GV_ON, GV_OFF, GV_NUM, GV_INFO, GV_SWON, GV_SWOFF };   /* SWON / SWOFF: drawn as a toggle switch */
/* the row's icon (gk/menu_gk.comp): the high 4 bits of its style byte */
enum { GIC_NONE, GIC_FRAMES, GIC_GAUGE, GIC_LOCK, GIC_BARS, GIC_PERSON, GIC_PICTURE, GIC_GEAR, GIC_POWER, GIC_DIAMOND,
       GIC_PALETTE, GIC_LAYERS, GIC_CUT, GIC_BACK, GIC_DOC, GIC_CLOUD };
static void gk_icon(int row, int id) { g_ui[64 + MH_UI_ROWS * MH_UI_COLS + row] = (uint8_t)((g_ui[64 + MH_UI_ROWS * MH_UI_COLS + row] & 15) | id << 4); }
/* a description line: small text, lined up with the labels */
static void gk_desc(int row, const char *s) {
  char v[96]; while (*s == ' ') s++;
  snprintf(v, sizeof v, "      %s", s); ui_line(row, 6, v);
}
/* the value ends 3 columns from the right edge, the same with the row selected or not; GK_UI_VCLR holds its colour in
 * the low 4 bits and its length in the high 4 (the shader draws a pill around it, and the arrows on the selected row) */
static void gk_item(int row, int sel, const char *label, const char *value, int colour) {
  char l[2 * MH_UI_COLS + 8];
  const int vv = (int)strlen(value);
  int col = MH_UI_COLS - 3 - vv;
  int n = snprintf(l, sizeof l, "   %s", label);
  if (n > (int)sizeof l - 1) n = (int)sizeof l - 1;
  if (n + 2 > col) col = n + 2;               /* a long label first */
  while (n < col) l[n++] = ' ';
  snprintf(l + n, sizeof l - n, "%s", value);
  ui_line(row, sel ? 2 : 0, l);
  g_ui[GK_UI_VCOL + row] = (uint8_t)col; g_ui[GK_UI_VCLR + row] = (uint8_t)(colour | (vv < 15 ? vv : 15) << 4);
}
static void gk_onoff_item(int row, int sel, const char *label, int v) { gk_item(row, sel, label, v ? "On" : "Off", v ? GV_SWON : GV_SWOFF); }
static const char *gk_rate_name(int fps) { return fps == 30 ? "30 / 60" : fps == 50 ? "50 / 100" : "40 / 80"; }

static void gk_trunc(char *d, size_t cap, const char *s, int maxc) {
  int n = (int)strlen(s);
  if (n <= maxc) { snprintf(d, cap, "%s", s); return; }
  snprintf(d, cap, "%.*s..", maxc - 2, s);
}
/* ---- status bar (gk/overlay_gk.comp): text built here once a second, coloured per character ---- */
enum { GB_WHITE, GB_DIM, GB_PINK, GB_CYAN, GB_AMBER, GB_VIOLET, GB_MINT, GB_ROSE };
static int g_bar_n;
static void gk_bar_put(const char *s, int colour) {
  for (; *s && g_bar_n < GK_BAR_MAX; s++, g_bar_n++) {
    g_ui[GK_UI_BARTXT + g_bar_n] = (uint8_t)*s; g_ui[GK_UI_BARCLR + g_bar_n] = (uint8_t)colour;
  }
}
/* ---- console metrics for the bar, read once a second in this process. Each one is left out of the bar when its call
 * fails or the function is missing (weak imports). The SoC sensor is shown as GPU: the GPU sits on that chip and no
 * GPU-only sensor or GPU load figure is exposed to a payload. sysctlbyname is refused on the console, so CPU use and RAM
 * follow PrefBar's telemetry (GPL-3.0, github.com/X1NONs/PrefBar), which takes them from etaHEN's shellui:
 *   CPU use: the user + system time of the eight SceIdleCpu<n> idle threads (sceKernelGetCpuUsage); a core's use is
 *            100 % minus the share of the interval its idle thread ran. The bar shows the average of the cores.
 *   RAM:     get_page_table_stats(1, 1, &total_mb, &free_mb).
 * The first sample is logged (mihawk.txt, "gk bar metrics:"). */
struct gk_sys { int cpu_t, soc_t, cpu_pct, ram_mb10; };
struct gk_thread_stat { int32_t lo_data; uint32_t tid; int64_t user_s, user_ns, sys_s, sys_ns; };   /* 0x28 bytes */
_Static_assert(sizeof(struct gk_thread_stat) == 0x28, "sceKernelGetCpuUsage record");
extern int sceKernelGetCpuUsage(struct gk_thread_stat *, int32_t *) __attribute__((weak));
extern int sceKernelGetThreadName(uint32_t, char *) __attribute__((weak));
extern int get_page_table_stats(int, int, int *, int *) __attribute__((weak));
#define GK_NCORES 8
#define GK_MAX_THREADS 3072
static struct gk_thread_stat g_threads[GK_MAX_THREADS];
static uint32_t g_idle_tid[GK_NCORES];
static unsigned g_idle_mask, g_prev_mask;
static double g_prev_idle[GK_NCORES], g_prev_t[GK_NCORES];
static int g_sys_logged;
static FILE *g_sys_log;
static double gk_now_s(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
/* average CPU use in %, or -1; *nthreads and *ncores for the log */
static int gk_cpu_use(int *nthreads, int *ncores) {
  *nthreads = -1; *ncores = 0;
  if (!sceKernelGetCpuUsage) return -1;
  int32_t n = GK_MAX_THREADS;
  if (sceKernelGetCpuUsage(g_threads, &n) != 0 || n <= 0) return -1;
  if (n > GK_MAX_THREADS) n = GK_MAX_THREADS;
  *nthreads = n;
  if (g_idle_mask != (1u << GK_NCORES) - 1 && sceKernelGetThreadName) {     /* find the idle threads */
    for (int i = 0; i < n; i++) {
      char name[0x40] = {0}; int core = -1;
      if (sceKernelGetThreadName(g_threads[i].tid, name) == 0 && sscanf(name, "SceIdleCpu%d", &core) == 1 &&
          core >= 0 && core < GK_NCORES && !(g_idle_mask & (1u << core))) {
        g_idle_tid[core] = g_threads[i].tid; g_idle_mask |= 1u << core;
      }
    }
  }
  const double now = gk_now_s();
  double sum = 0; int cnt = 0;
  for (int c = 0; c < GK_NCORES; c++) {
    if (!(g_idle_mask & (1u << c))) continue;
    int i = 0;
    while (i < n && g_threads[i].tid != g_idle_tid[c]) i++;
    if (i == n) { g_idle_mask &= ~(1u << c); g_prev_mask &= ~(1u << c); continue; }   /* gone: find it again */
    const double idle = g_threads[i].user_s + g_threads[i].user_ns / 1e9 + g_threads[i].sys_s + g_threads[i].sys_ns / 1e9;
    if ((g_prev_mask & (1u << c)) && now > g_prev_t[c]) {
      double f = (idle - g_prev_idle[c]) / (now - g_prev_t[c]);
      if (f > 1) f = 1;
      if (f < 0) f = 0;
      sum += (1 - f) * 100; cnt++;
    }
    g_prev_idle[c] = idle; g_prev_t[c] = now; g_prev_mask |= 1u << c;
  }
  *ncores = __builtin_popcount(g_idle_mask);
  return cnt ? (int)(sum / cnt + .5) : -1;
}
static void gk_sys_sample(struct gk_sys *m) {
  m->cpu_t = m->soc_t = m->cpu_pct = m->ram_mb10 = -1;
  int t = 0, rc_c = sceKernelGetCpuTemperature(&t);
  if (!rc_c && t > 0 && t < 125) m->cpu_t = t;
  int rc_s = sceKernelGetSocSensorTemperature(0, &t);
  if (!rc_s && t > 0 && t < 125) m->soc_t = t;
  int nthreads, ncores;
  m->cpu_pct = gk_cpu_use(&nthreads, &ncores);
  int total = 0, fr = 0, rc_m = get_page_table_stats ? get_page_table_stats(1, 1, &total, &fr) : -2;
  if (rc_m != -1 && rc_m != -2 && total > 0 && total <= 20480 && fr >= 0 && fr <= total)
    m->ram_mb10 = (total - fr) * 10 / 1024;
  if (!g_sys_logged && g_sys_log) {
    g_sys_logged = 1;
    fprintf(g_sys_log, "gk bar metrics: cpu_temp rc=%d soc rc=%d; cpu use: GetCpuUsage %s, %d threads, %d of %d idle "
            "threads found; RAM: get_page_table_stats %s rc=%d total=%d MB free=%d MB\n", rc_c, rc_s,
            sceKernelGetCpuUsage ? "present" : "missing", nthreads, ncores, GK_NCORES,
            get_page_table_stats ? "present" : "missing", rc_m, total, fr);
  }
}
static void gk_bar_sep(void);
/* real10 / out10: FPS x10; drs_pct: game render scale (0 = unknown) */
static void gk_bar_update(pid_t pid, uint32_t real10, uint32_t out10, int drs_pct) {
  char v[32];
  struct gk_sys m; gk_sys_sample(&m);
  const int tgt = gk_session_fps();
  memset(g_ui + GK_UI_BAR, 0, MH_UI_BYTES - GK_UI_BAR);
  g_bar_n = 0;
  int health = real10 * 100 >= (uint32_t)tgt * 960 ? GB_MINT : real10 * 100 >= (uint32_t)tgt * 850 ? GB_AMBER : GB_ROSE;
  gk_bar_put("GAME ", GB_PINK);
  snprintf(v, sizeof v, "%u.%u", real10 / 10, real10 % 10); gk_bar_put(v, health); gk_bar_put(" FPS", GB_DIM);
  gk_bar_sep();
  if (g_set.fg) {
    gk_bar_put("LSFG ", GB_CYAN);
    snprintf(v, sizeof v, "%u.%u", out10 / 10, out10 % 10); gk_bar_put(v, GB_WHITE); gk_bar_put(" FPS", GB_DIM);
  } else { gk_bar_put("LSFG ", GB_CYAN); gk_bar_put("OFF", GB_DIM); }
  gk_bar_sep();
  gk_bar_put("TARGET ", GB_AMBER);
  snprintf(v, sizeof v, "%d", tgt); gk_bar_put(v, GB_WHITE);
  gk_bar_put(gk_lock_active() ? " LOCK" : " +", gk_lock_active() ? GB_MINT : GB_DIM);
  if (drs_pct > 0) {
    gk_bar_sep();
    gk_bar_put("RES ", GB_VIOLET);
    snprintf(v, sizeof v, "%d%%", drs_pct); gk_bar_put(v, GB_WHITE);
  }
  if (m.cpu_t > 0 || m.cpu_pct >= 0) {      /* temperatures: amber from 75, rose from 85 degrees */
    gk_bar_sep();
    gk_bar_put("CPU ", GB_MINT);
    if (m.cpu_t > 0) { snprintf(v, sizeof v, "%d\xb0" "C", m.cpu_t); gk_bar_put(v, m.cpu_t >= 85 ? GB_ROSE : m.cpu_t >= 75 ? GB_AMBER : GB_WHITE); }
    if (m.cpu_t > 0 && m.cpu_pct >= 0) gk_bar_put(" ", GB_WHITE);
    if (m.cpu_pct >= 0) { snprintf(v, sizeof v, "%d%%", m.cpu_pct); gk_bar_put(v, GB_WHITE); }
  }
  if (m.soc_t > 0) {
    gk_bar_sep();
    gk_bar_put("GPU ", GB_VIOLET);
    snprintf(v, sizeof v, "%d\xb0" "C", m.soc_t); gk_bar_put(v, m.soc_t >= 85 ? GB_ROSE : m.soc_t >= 75 ? GB_AMBER : GB_WHITE);
  }
  if (m.ram_mb10 > 0) {
    gk_bar_sep();
    gk_bar_put("RAM ", GB_AMBER);
    snprintf(v, sizeof v, "%d.%d", m.ram_mb10 / 10, m.ram_mb10 % 10); gk_bar_put(v, GB_WHITE); gk_bar_put(" GB", GB_DIM);
  }
  g_ui[GK_UI_BAR] = (uint8_t)g_bar_n;
  kernel_proc_copyin(pid, g_ui + GK_UI_BAR, MH_STATE_ADDR + __builtin_offsetof(struct mh_state, ui) + GK_UI_BAR,
                     MH_UI_BYTES - GK_UI_BAR);
}
static void gk_bar_sep(void) { gk_bar_put("  |  ", GB_DIM); }

/* UI buffer byte 4: 1 when the game outputs HDR (PQ, BT.2020). gk/menu_gk.comp and gk/overlay_gk.comp then convert
 * their SDR colours (sRGB, white at 203 nits as BT.2408 recommends for graphics) instead of writing them unchanged */
#define GK_UI_HDR 4
static int g_gk_hdr;
static void gk_hdr_push(pid_t pid, int hdr) {
  g_gk_hdr = hdr; g_ui[GK_UI_HDR] = (uint8_t)hdr;
  kernel_proc_copyin(pid, &g_ui[GK_UI_HDR], MH_STATE_ADDR + __builtin_offsetof(struct mh_state, ui) + GK_UI_HDR, 1);
}
/* UI buffer byte 5: the sharpening level (gk/sharpen.comp: 0 off, 1 low, 2 medium, 3 high), read by its passes every frame */
#define GK_UI_SHARP 5
/* UI buffer byte 6: the colour look (gk/sharpen.comp, same passes: 0 off, 1 subtle, 2 vivid, 3 cinema) */
#define GK_UI_COLOUR 6
/* UI buffer byte 7: 1 when the UI mask runs, so the sharpening and colour leave the HUD's blocks alone (gk/sharpen.comp) */
#define GK_UI_HUDMASK 7
static void gk_sharp_push(pid_t pid) {
  g_ui[GK_UI_SHARP] = (uint8_t)g_sharp; g_ui[GK_UI_COLOUR] = (uint8_t)g_colour; g_ui[GK_UI_HUDMASK] = (uint8_t)gk_hud_live();
  kernel_proc_copyin(pid, &g_ui[GK_UI_SHARP], MH_STATE_ADDR + __builtin_offsetof(struct mh_state, ui) + GK_UI_SHARP, 3);
}
/* the header (gk/menu_gk.comp): row 0 the name (style 5), row 1 the page (style 8), row 2 the state (style 7) */
static void gk_header(const char *page) {
  char v[96];
  ui_line(0, 5, "    PROSPERO-SK-LSFG");            /* after the app's mark */
  while (*page == ' ') page++;
  snprintf(v, sizeof v, "          %s", page); ui_line(1, 8, v);
  const int sfps = gk_session_fps();
  if (g_set.fg) snprintf(v, sizeof v, "    %d REAL  \xc2\xb7   %d SHOWN  \xc2\xb7   %s", sfps, 2 * sfps, g_gk_hdr ? "HDR 10-BIT" : "SDR 8-BIT");
  else snprintf(v, sizeof v, "    %d REAL  \xc2\xb7   FRAME GEN OFF  \xc2\xb7   %s", sfps, g_gk_hdr ? "HDR 10-BIT" : "SDR 8-BIT");
  ui_line(2, 7, v);
}
static void gk_ui_build(void) {
  memset(g_ui, 0, GK_UI_BAR);               /* the status bar keeps its text */
  *(uint32_t *)g_ui = g_menu_open ? 1u : 0u;
  g_ui[GK_UI_HDR] = (uint8_t)g_gk_hdr;
  g_ui[GK_UI_SHARP] = (uint8_t)g_sharp; g_ui[GK_UI_COLOUR] = (uint8_t)g_colour; g_ui[GK_UI_HUDMASK] = (uint8_t)gk_hud_live();
  char v[96], d[96];
  if (g_page == GP_MAIN) {
    gk_header("  GTA VI  ·  2X LSFG  ·  " LPZ_VERSION);
    const int sfps = gk_session_fps();
    gk_onoff_item(3, g_sel == GM_FG, "Frame generation", g_set.fg);
    gk_item(4, g_sel == GM_RATE, "Frame rate (real / shown)", gk_rate_name(g_pcfg.target_fps), GV_NUM);
    if (gk_lock_allowed(sfps)) gk_onoff_item(5, g_sel == GM_LOCK, "FPS lock", g_gk_lock);
    else gk_item(5, g_sel == GM_LOCK, "FPS lock", "40+", GV_INFO);
    gk_onoff_item(6, g_sel == GM_FPS, "Status bar", g_set.fps);
#ifdef GK_CHARFIX
    if (g_cf_avail) gk_onoff_item(7, g_sel == GM_CF, "Character fix", g_cf_on);
    else gk_item(7, g_sel == GM_CF, "Character fix", "N/A", GV_INFO);
#else
    gk_item(7, g_sel == GM_CF, "Character fix", "N/A", GV_INFO);
#endif
    ui_action(8, g_sel == GM_PICTURE, "Picture  >");
    ui_action(9, g_sel == GM_PATCHES, "Game patches  >");
    ui_action(10, g_sel == GM_CLOSE, "Save and close");
    gk_icon(3, GIC_FRAMES); gk_icon(4, GIC_GAUGE); gk_icon(5, GIC_LOCK); gk_icon(6, GIC_BARS); gk_icon(7, GIC_PERSON);
    gk_icon(8, GIC_PICTURE); gk_icon(9, GIC_GEAR); gk_icon(10, GIC_POWER);
    int non = 0; for (int i = 0; i < g_nxml; i++) non += g_xml[i].on;
    switch (g_sel) {
      case GM_FG: snprintf(d, sizeof d, "     One generated frame per real frame."); break;
      case GM_RATE:
        if (g_pcfg.target_fps != g_pcfg_boot.target_fps) snprintf(d, sizeof d, "     Next launch. This session: %s FPS.", gk_rate_name(sfps));
        else snprintf(d, sizeof d, "     Game target. Applies at the next launch.");
        break;
      case GM_LOCK:
        if (!gk_lock_allowed(sfps)) snprintf(d, sizeof d, "     No lock at 40: the game runs at 40+.");
        else if (g_gk_lock) snprintf(d, sizeof d, "     Holds the game at %d FPS (%d shown).", sfps, 2 * sfps);
        else snprintf(d, sizeof d, "     Off: the game may run past %d FPS.", sfps);
        break;
      case GM_FPS: snprintf(d, sizeof d, "     FPS, CPU, GPU and RAM at the top."); break;
      case GM_CF: snprintf(d, sizeof d, "     Player from the real frame (no cuts)."); break;
      case GM_PICTURE: snprintf(d, sizeof d, "     Sharpness, colour, HUD and camera cuts."); break;
      case GM_PATCHES: snprintf(d, sizeof d, "     %d XML entr%s found, %d switched on", g_nxml, g_nxml == 1 ? "y" : "ies", non); break;
      default: snprintf(d, sizeof d, "     Saves the settings and closes."); break;
    }
    gk_desc(12, d);
  } else if (g_page == GP_PICTURE) {
    gk_header("  PICTURE  ·  APPLIES AT ONCE");
    if (g_sh_avail) {
      gk_item(3, g_sel == GI_SHARP, "Sharpness", GK_SHARP_NAME[g_sharp], g_sharp ? GV_NUM : GV_OFF);
      gk_item(4, g_sel == GI_COLOUR, "Colour", GK_COLOUR_NAME[g_colour], g_colour ? GV_NUM : GV_OFF);
    } else {
      gk_item(3, g_sel == GI_SHARP, "Sharpness", "N/A", GV_INFO);
      gk_item(4, g_sel == GI_COLOUR, "Colour", "N/A", GV_INFO);
    }
    if (g_po_avail & 1) gk_onoff_item(5, g_sel == GI_HUD, "HUD from the real frame", g_hud_on);
    else gk_item(5, g_sel == GI_HUD, "HUD from the real frame", "N/A", GV_INFO);
    if (g_po_avail & 2) gk_onoff_item(6, g_sel == GI_CUTS, "Camera cuts", g_cuts_on);
    else gk_item(6, g_sel == GI_CUTS, "Camera cuts", "N/A", GV_INFO);
    ui_action(8, g_sel == GI_BACK, "Back");
    gk_icon(3, GIC_DIAMOND); gk_icon(4, GIC_PALETTE); gk_icon(5, GIC_LAYERS); gk_icon(6, GIC_CUT); gk_icon(8, GIC_BACK);
    switch (g_sel) {
      case GI_SHARP: snprintf(d, sizeof d, "     AMD RCAS on real and generated frames."); break;
      case GI_COLOUR: snprintf(d, sizeof d, "     %s", g_colour == 1 ? "A touch more colour and depth." : g_colour == 2 ? "Richer colour, more contrast." :
                                                   g_colour == 3 ? "Deep contrast, softer colour." : "Vibrance and contrast, all frames."); break;
      case GI_HUD: snprintf(d, sizeof d, "     Minimap and text steady in generated frames."); break;
      case GI_CUTS: snprintf(d, sizeof d, "     No blend of two shots at a cutscene cut."); break;
      default: snprintf(d, sizeof d, "     Back to the main page."); break;
    }
    gk_desc(11, d);
  } else if (g_page == GP_PATCHES) {
    gk_header("  GAME PATCHES  ·  NEXT LAUNCH");
    gk_onoff_item(3, g_sel == GQ_MB, "Motion blur off", g_pcfg.motion_blur_off);
    gk_onoff_item(4, g_sel == GQ_WEATHER, "Weather variation fix", g_pcfg.weather_fix);
    gk_onoff_item(5, g_sel == GQ_PERF, "Performance graphics", g_pcfg.perf_graphics);
    gk_item(6, g_sel == GQ_XMLON, "XML patches", g_pcfg.xml ? "Apply" : "Ignore", g_pcfg.xml ? GV_ON : GV_OFF);
    snprintf(v, sizeof v, "Your XML patches (%d)  >", g_nxml);
    ui_action(8, g_sel == GQ_XML, v);
    ui_action(10, g_sel == GQ_BACK, "Back");
    gk_icon(3, GIC_FRAMES); gk_icon(4, GIC_CLOUD); gk_icon(5, GIC_GAUGE); gk_icon(6, GIC_DOC); gk_icon(8, GIC_DOC); gk_icon(10, GIC_BACK);
    static const char *const HELP[GQ_N] = {
      "     Motion blur smears generated frames.",
      "     Restores the story-mode weather cycle.",
      "     Lighter shadows: GPU time for LSFG.",
      "     Off: no XML entry is written at launch.",
      "     From /data/lpz/patches/*.xml",
      "",
    };
    gk_desc(11, HELP[g_sel]);
  } else {
    snprintf(v, sizeof v, "  XML PATCHES (%d)  ·  %s", g_nxml, g_pcfg.xml ? "NEXT LAUNCH" : "SET TO IGNORE");
    gk_header(v);
    if (!g_nxml) {
      ui_line(3, 0, "   No XML patches found at this launch.");
      gk_desc(5, "Copy .xml files to /data/lpz/patches/");
      gk_desc(6, "and restart the game.");
    }
    for (int r = 0; r < GK_XML_ROWS && g_xml_top + r < g_nxml; r++) {
      const struct gk_xml *x = &g_xml[g_xml_top + r];
      const int na = !strcmp(x->state, "na"), clash = x->on && !na && gk_xml_clash(g_xml_top + r) >= 0;
      const char *val = na ? "N/A" : clash ? "On !" : x->on ? "On" : "Off";
      gk_trunc(d, sizeof d, x->name, MH_UI_COLS - 3 - 11);
      gk_item(3 + r, g_sel == g_xml_top + r, d, val, clash ? GV_NUM : x->on && !na ? GV_ON : GV_OFF);
      gk_icon(3 + r, GIC_DOC);
    }
    if (g_nxml && g_sel < g_nxml) {
      const struct gk_xml *x = &g_xml[g_sel];
      const char *st = x->state;
      const int clash = strcmp(st, "na") ? gk_xml_clash(g_sel) : -1;
      if (!strcmp(st, "applied")) snprintf(d, sizeof d, "Applied at this launch");
      else if (!strcmp(st, "already")) snprintf(d, sizeof d, "Already in place at this launch");
      else if (!strcmp(st, "skipped") || !strcmp(st, "na")) snprintf(d, sizeof d, "%s", st[0] == 's' ? "Skipped at this launch" : "Cannot be used");
      else snprintf(d, sizeof d, "Not applied at this launch");
      char st_line[MH_UI_COLS + 1]; snprintf(st_line, sizeof st_line, "%-*s%2d/%-2d", MH_UI_COLS - 8, d, g_sel + 1, g_nxml);
      snprintf(v, sizeof v, "      %s", st_line);
      ui_line(10, 3, v);
      /* the note in two lines; the second gives way to a conflict warning */
      const char *txt = (!strcmp(st, "skipped") || !strcmp(st, "na")) && x->why[0] ? x->why : x->note;
      char w[2][MH_UI_COLS + 1] = {{0}};
      int nl = gk_wrap(txt, MH_UI_COLS - 4, w, clash >= 0 ? 1 : 2);
      for (int k = 0; k < nl; k++) gk_desc(11 + k, w[k]);
      if (clash >= 0) {
        char nm[MH_UI_COLS]; gk_trunc(nm, sizeof nm, g_xml[clash].name, MH_UI_COLS - 22);
        snprintf(v, sizeof v, "  ! Not together with: %s", nm);
        ui_line(12, 1, v);
      }
    }
  }
  snprintf(v, sizeof v, "    Quick on/off: %s", COMBOS[g_set.c_fg].name);
  ui_line(13, 3, v);
  ui_line(14, 3, g_page ? "    \xc2\x84  Select     \xc2\x80  Change     \xc2\x81  Back"
                        : "    \xc2\x84  Select     \xc2\x80  Change     \xc2\x81  Close");
  ui_line(15, 4, g_msg[0] ? g_msg : "");
}

static int gk_pcfg_changed(void) { return memcmp(&g_pcfg, &g_pcfg_boot, sizeof g_pcfg) != 0 || g_xml_dirty; }
static void gk_menu_init(FILE *log) {
  g_sys_log = log;
  gk_patch_cfg_load(&g_pcfg); g_pcfg_boot = g_pcfg;
  gk_xml_load(log);
  uint64_t a = gk_rdtsc(); usleep(200000); g_gk_tsc_mhz = (gk_rdtsc() - a) / 200000.0;
  if (log) fprintf(log, "gk menu: frame-rate target %d real FPS this session, FPS lock %s (clock %.1f MHz)\n",
                   gk_session_fps(), gk_lock_active() ? "on" : g_gk_lock ? "off (not used at 40)" : "off", g_gk_tsc_mhz);
}

static void gk_menu_close(FILE *log) {
  g_menu_open = 0; g_page = GP_MAIN; g_sel = 0;
  gk_settings_save();
  if (gk_pcfg_changed()) gk_patch_cfg_save(&g_pcfg);
  if (log) fprintf(log, "gk menu: closed (fg=%d fps=%d lock=%d char_fix=%d sharpness=%d colour=%d hud_mask=%d scene_cuts=%d target=%d patches mb=%d weather=%d perf=%d xml=%d)\n",
                   g_set.fg, g_set.fps, g_gk_lock, g_cf_on, g_sharp, g_colour, g_hud_on, g_cuts_on, g_pcfg.target_fps, g_pcfg.motion_blur_off, g_pcfg.weather_fix,
                   g_pcfg.perf_graphics, g_pcfg.xml);
  if (gk_pcfg_changed()) notify("gk-lzp-lsfg: frame-rate and game patch changes apply after a cold reboot");
}

#define GK_MENU_CLOSE_US 120000   /* at least two real frames at 25 FPS without the menu before frame generation resumes */
/* called every ~10 ms with the raw buttons (before mh_pad's mask) */
static void gk_menu_tick(pid_t pid, uint32_t b, uint64_t now_ms, FILE *log) {
  uint32_t cm = COMBOS[g_set.c_menu].mask, cf = COMBOS[g_set.c_fg].mask, pressed = b & ~g_prev_b;
  int changed = 0, live = 0;
  const int was_open = g_menu_open;
  if ((b & cm) == cm) { if (!g_hold_menu_ms) g_hold_menu_ms = now_ms; } else g_hold_menu_ms = 0;
  if ((b & cf) == cf) { if (!g_hold_fg_ms) g_hold_fg_ms = now_ms; } else g_hold_fg_ms = 0;
  if (!(b & (cm | cf))) g_combo_fired = 0;
  if (!g_combo_fired && g_hold_menu_ms && now_ms - g_hold_menu_ms >= 400) {
    g_combo_fired = 1; g_msg[0] = 0;
    if (g_menu_open) gk_menu_close(log);
    else { g_menu_open = 1; g_page = GP_MAIN; g_sel = 0; if (log) fprintf(log, "gk menu: opened\n"); }
    changed = live = 1;
  } else if (!g_combo_fired && g_hold_fg_ms && now_ms - g_hold_fg_ms >= 400) {
    g_combo_fired = 1; g_set.fg = !g_set.fg; gk_settings_save();
    changed = live = 1;
    notify(g_set.fg ? "gk-lzp-lsfg: frame generation ON" : "gk-lzp-lsfg: frame generation OFF");
    if (log) fprintf(log, "gk menu: shortcut frame gen %d\n", g_set.fg);
  } else if (g_menu_open && !(b & (BT_L1 | BT_R1))) {
    uint32_t nav = pressed;
    if (b & (BT_UP | BT_DOWN)) {                       /* auto-repeat while held */
      if (pressed & (BT_UP | BT_DOWN)) g_repeat_ms = now_ms + 350;
      else if (now_ms >= g_repeat_ms) { nav |= b & (BT_UP | BT_DOWN); g_repeat_ms = now_ms + 120; }
    }
    int nit = g_page == GP_MAIN ? GM_N : g_page == GP_PICTURE ? GI_N : g_page == GP_PATCHES ? GQ_N : (g_nxml ? g_nxml : 1);
    if (nav & BT_UP) { g_sel = (g_sel + nit - 1) % nit; changed = 1; }
    if (nav & BT_DOWN) { g_sel = (g_sel + 1) % nit; changed = 1; }
    if (g_page == GP_XML) {                            /* keep the selection on screen */
      if (g_sel < g_xml_top) g_xml_top = g_sel;
      if (g_sel >= g_xml_top + GK_XML_ROWS) g_xml_top = g_sel - GK_XML_ROWS + 1;
    }
    int d = (pressed & BT_RIGHT) ? 1 : (pressed & BT_LEFT) ? -1 : (pressed & BT_CROSS) ? 1 : 0;
    if (d) {
      changed = 1; g_msg[0] = 0;
      if (g_page == GP_MAIN) switch (g_sel) {
        case GM_FG: g_set.fg = !g_set.fg; live = 1; break;
        case GM_RATE: {
          static const int R[3] = {30, 40, 50};
          int i = g_pcfg.target_fps == 30 ? 0 : g_pcfg.target_fps == 50 ? 2 : 1;
          g_pcfg.target_fps = R[(i + (d > 0 ? 1 : 2)) % 3];
          snprintf(g_msg, sizeof g_msg, "  Applies at the next launch (cold reboot)");
          break;
        }
        case GM_LOCK:
          if (!gk_lock_allowed(gk_session_fps())) { snprintf(g_msg, sizeof g_msg, "  No FPS lock at 40 / 80"); break; }
          g_gk_lock = !g_gk_lock; gk_pace_push(pid);
          if (log) fprintf(log, "gk menu: FPS lock %s at %d FPS\n", g_gk_lock ? "on" : "off", gk_session_fps());
          break;
        case GM_FPS: g_set.fps = !g_set.fps; g_bar_dirty = 1; break;   /* lists rebuilt with / without its passes */
        case GM_CF:
#ifdef GK_CHARFIX
          if (!g_cf_avail) { snprintf(g_msg, sizeof g_msg, "  Not available with this pack"); break; }
          g_cf_on = !g_cf_on; gk_cf_push(pid); g_cf_dirty = 1;
          if (log) fprintf(log, "gk menu: character fix %s\n", g_cf_on ? "on" : "off");
#else
          snprintf(g_msg, sizeof g_msg, "  Not in this build");
#endif
          break;
        case GM_PICTURE: if (pressed & (BT_CROSS | BT_RIGHT)) { g_page = GP_PICTURE; g_sel = 0; } break;
        case GM_PATCHES: if (pressed & (BT_CROSS | BT_RIGHT)) { g_page = GP_PATCHES; g_sel = 0; } break;
        case GM_CLOSE: if (pressed & BT_CROSS) { gk_menu_close(log); live = 1; } break;
      } else if (g_page == GP_PICTURE) switch (g_sel) {
        case GI_SHARP: {
#ifdef GK_SHARP
          if (!g_sh_avail) { snprintf(g_msg, sizeof g_msg, "  Not available with this pack"); break; }
          const int was = g_sharp || g_colour;
          g_sharp = (g_sharp + 4 + d) % 4; gk_sharp_push(pid);
          if (!was != !(g_sharp || g_colour)) g_sharp_dirty = 1;   /* off <-> on: the frame generation lists change */
          if (log) fprintf(log, "gk menu: sharpness %s\n", GK_SHARP_NAME[g_sharp]);
#else
          snprintf(g_msg, sizeof g_msg, "  Not in this build");
#endif
          break;
        }
        case GI_COLOUR: {
#ifdef GK_SHARP
          if (!g_sh_avail) { snprintf(g_msg, sizeof g_msg, "  Not available with this pack"); break; }
          const int was = g_sharp || g_colour;
          g_colour = (g_colour + 4 + d) % 4; gk_sharp_push(pid);
          if (!was != !(g_sharp || g_colour)) g_sharp_dirty = 1;
          if (log) fprintf(log, "gk menu: colour %s\n", GK_COLOUR_NAME[g_colour]);
#else
          snprintf(g_msg, sizeof g_msg, "  Not in this build");
#endif
          break;
        }
        case GI_HUD:
          if (!(g_po_avail & 1)) { snprintf(g_msg, sizeof g_msg, "  Not available (switch file or pack)"); break; }
          g_hud_on = !g_hud_on; gk_po_live(pid); gk_sharp_push(pid);
          if (log) fprintf(log, "gk menu: HUD from the real frame %s\n", g_hud_on ? "on" : "off");
          break;
        case GI_CUTS:
          if (!(g_po_avail & 2)) { snprintf(g_msg, sizeof g_msg, "  Not available (switch file or pack)"); break; }
          g_cuts_on = !g_cuts_on; gk_po_live(pid);
          if (log) fprintf(log, "gk menu: camera cuts %s\n", g_cuts_on ? "on" : "off");
          break;
        case GI_BACK: if (pressed & (BT_CROSS | BT_LEFT)) { g_page = GP_MAIN; g_sel = GM_PICTURE; } break;
      } else if (g_page == GP_PATCHES) switch (g_sel) {
        case GQ_MB: g_pcfg.motion_blur_off = !g_pcfg.motion_blur_off; break;
        case GQ_WEATHER: g_pcfg.weather_fix = !g_pcfg.weather_fix; break;
        case GQ_PERF: g_pcfg.perf_graphics = !g_pcfg.perf_graphics; break;
        case GQ_XMLON: g_pcfg.xml = !g_pcfg.xml; break;
        case GQ_XML: if (pressed & (BT_CROSS | BT_RIGHT)) { g_page = GP_XML; g_sel = 0; g_xml_top = 0; } break;
        case GQ_BACK: if (pressed & (BT_CROSS | BT_LEFT)) { g_page = GP_MAIN; g_sel = GM_PATCHES; } break;
      } else if (g_nxml && g_sel < g_nxml) {
        struct gk_xml *x = &g_xml[g_sel];
        if (!strcmp(x->state, "na")) snprintf(g_msg, sizeof g_msg, "  This entry cannot be used here");
        else if (gk_flag_set(x->id, !x->on)) {
          x->on = !x->on; g_xml_dirty = 1;
          if (log) fprintf(log, "gk menu: xml %08x \"%s\" -> %s\n", x->id, x->name, x->on ? "on" : "off");
          const int c = x->on ? gk_xml_clash(g_sel) : -1;     /* warned, not blocked: the user decides */
          if (c >= 0) {
            char nm[MH_UI_COLS]; gk_trunc(nm, sizeof nm, g_xml[c].name, MH_UI_COLS - 22);
            snprintf(g_msg, sizeof g_msg, "  ! Switch off %s first", nm);
          }
        } else snprintf(g_msg, sizeof g_msg, "  Could not write the switch file");
      }
      if (g_page != GP_MAIN && gk_pcfg_changed() && !g_msg[0])
        snprintf(g_msg, sizeof g_msg, "  Applies at the next launch (cold reboot)");
      /* written at once: a cold reboot with the menu still open keeps the change too */
      if (g_menu_open) {
        gk_settings_save();
        if (!gk_patch_cfg_save(&g_pcfg)) snprintf(g_msg, sizeof g_msg, "  Could not save " GK_PATCH_CFG);
      }
    }
    if (pressed & BT_CIRCLE) {
      if (g_page == GP_XML) { g_page = GP_PATCHES; g_sel = GQ_XML; changed = 1; }
      else if (g_page == GP_PATCHES) { g_page = GP_MAIN; g_sel = GM_PATCHES; changed = 1; }
      else if (g_page == GP_PICTURE) { g_page = GP_MAIN; g_sel = GM_PICTURE; changed = 1; }
      else { gk_menu_close(log); changed = live = 1; }
    }
  }
  g_prev_b = b;
  if (was_open && !g_menu_open) {
    /* closed: the menu leaves the screen first, frame generation comes back after GK_MENU_CLOSE_US. The frame generation
     * lists draw no menu and keep no clean copy of its box (lsfg_build.h lp_skip_idle), so the first real frame they
     * interpolate from must already be one drawn without it. */
    ui_push(pid); usleep(GK_MENU_CLOSE_US); apply_live(pid);
    return;
  }
  if (live) apply_live(pid);
  if (changed) ui_push(pid);
}
