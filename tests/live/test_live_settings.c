/* Offline test of the plain-C part of src/live_settings.inc: which settings change live, clamping,
   the parts they need, Stock, Hud and MaxAspect parsing. Run:
   cc -O1 -o test_live_settings tests/live/test_live_settings.c -Isrc
   Prints LIVE SETTINGS PASSED (exit 0) or the failures. */
#include <stdio.h>
#include <string.h>
#include <stdarg.h>

static int g_cfgCursor = 100, g_cfgCompassSize = 100, g_cfgMouseSpeed = 100, g_cfgMouseFollow = 0, g_cfgCameraSpeed = 100, g_cfgDragScroll = 1, g_cfgDragMargin = 8, g_cfgHideSpaceQuads = 1, g_cfgTextSpacing = 1,
           g_cfgDescSpacing = 1, g_cfgJournalSpacing = 1, g_cfgHudOrbTops = 1, g_cfgHudTexels = 1, g_cfgMenuTexels = 1, g_cfgWideMenus = 1, g_cfgMenuHudOrbs = 1, g_cfgMenuButtons = 1, g_cfgChoiceHighlight = 1, g_cfgHudOpacity = 100, g_cfgHudFadeTime = 100, g_cfgBrightness = 100, g_cfgItemNumbers = 1, g_cfgHudCompass = 0,
           g_cfgTextBufferFlush = 1, g_cfgSharpCursor = 0, g_cfgSharpMovementTrail = 0, g_cfgTextureEdges = 0, g_cfgSharpPlayer = 0, g_cfgSharpNPCs = 0, g_cfgOptionsScreen = 0, g_cfgDialogBoxes = 1, g_cfgThumbOnTop = 1, g_cfgHudMouse = 1,
           g_cfgHud = 2, g_cfgWideBar = 1, g_cfgStock = 0;
static float g_cfgMaxAspect = 0;
static char g_log[8192];
#define LOG(...) do { size_t n_ = strlen(g_log); snprintf(g_log + n_, sizeof g_log - n_, __VA_ARGS__); } while (0)
static char* ftoa(float f, char* out) { sprintf(out, "%.3f", f); return out; }
#define LS_TEST
#include "live_settings.inc"

static int have_ui = 1, have_wrap = 1, have_lines = 1;
static int ls_need(int need) { return need == LS_UI ? have_ui : need == LS_WRAP ? have_wrap : need == LS_LINES ? have_lines : 1; }

/* a tiny ini: "Section.Key=value" pairs */
static const char* g_ini[32];
static const char* find(const char* sec, const char* key) {
    char k[96]; int i; snprintf(k, sizeof k, "%s.%s=", sec, key);
    for (i = 0; g_ini[i]; i++) if (!strncmp(g_ini[i], k, strlen(k))) return g_ini[i] + strlen(k);
    return 0;
}
static int ri(const char* sec, const char* key, int def) { const char* v = find(sec, key); int x; return v && sscanf(v, "%d", &x) == 1 ? x : def; }
static void rs(const char* sec, const char* key, const char* def, char* out, int cap) { const char* v = find(sec, key); snprintf(out, cap, "%s", v ? v : def); }
static const char* g_keep;   /* a line every later ini keeps (the aspect cap set by the live step) */
static void ini(const char* a, const char* b, const char* c, const char* d) { int n = 0; const char* l[4] = { a, b, c, d }; int i; for (i = 0; i < 4; i++) if (l[i]) g_ini[n++] = l[i]; if (g_keep) g_ini[n++] = g_keep; g_ini[n] = 0; }

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

int main(void) {
    int n;
    /* parsing */
    { int h, w;
      cfg_hud_parse("extended", &h, &w); CHECK(h == 2 && w == 1, "extended = right + bar");
      cfg_hud_parse("Right", &h, &w);    CHECK(h == 2 && w == 0, "right");
      cfg_hud_parse("center", &h, &w);   CHECK(h == 3 && w == 0, "center");
      cfg_hud_parse("stretched", &h, &w);CHECK(h == 0, "stretched");
      cfg_hud_parse("split", &h, &w);    CHECK(h == 1, "split"); }
    CHECK(cfg_aspect_parse("0") == 0 && cfg_aspect_parse("off") == 0, "no cap");
    CHECK(cfg_aspect_parse("16:9") > 1.777f && cfg_aspect_parse("16:9") < 1.778f, "16:9");
    CHECK(cfg_aspect_parse("2.39") > 2.389f && cfg_aspect_parse("2.39") < 2.391f, "2.39");
    CHECK(cfg_aspect_parse("1:1") > 1.333f && cfg_aspect_parse("1:1") < 1.334f, "never below 4:3");

    /* nothing changed: the defaults the DLL started with (Hud=extended, MaxAspect 0) */
    ini(0, 0, 0, 0);
    n = ls_apply(ri, rs);
    CHECK(n == 0 && g_lsLater == 0, "an ini with the defaults changes nothing (%d, %d)", n, g_lsLater);

    ini("Fixes.SharpPlayer=1", 0, 0, 0);
    CHECK(ls_apply(ri, rs) == 1 && g_cfgSharpPlayer && !g_cfgSharpNPCs, "player only");
    ini("Fixes.SharpNPCs=1", 0, 0, 0);
    CHECK(ls_apply(ri, rs) == 2 && !g_cfgSharpPlayer && g_cfgSharpNPCs, "NPCs only");
    ini("Fixes.SharpPlayer=1", "Fixes.SharpNPCs=1", 0, 0);
    CHECK(ls_apply(ri, rs) == 1 && g_cfgSharpPlayer && g_cfgSharpNPCs, "both groups");
    ini(0, 0, 0, 0);
    CHECK(ls_apply(ri, rs) == 2 && !g_cfgSharpPlayer && !g_cfgSharpNPCs, "restore smoothing");

    ini("Fixes.SharpMovementTrail=1", 0, 0, 0);
    CHECK(ls_apply(ri, rs) == 1 && g_cfgSharpMovementTrail && !g_cfgSharpCursor &&
          !g_cfgSharpPlayer && !g_cfgSharpNPCs, "movement trail alone");
    ini("Fixes.SharpMovementTrail=1", "Fixes.SharpCursor=1", "Fixes.SharpPlayer=1", "Fixes.SharpNPCs=1");
    CHECK(ls_apply(ri, rs) == 3 && g_cfgSharpMovementTrail && g_cfgSharpCursor &&
          g_cfgSharpPlayer && g_cfgSharpNPCs, "trail with other sharp options");
    ini(0, 0, 0, 0);
    CHECK(ls_apply(ri, rs) == 4 && !g_cfgSharpMovementTrail, "trail defaults off");
    ini("Fixes.TextureEdges=1", 0, 0, 0);
    CHECK(ls_apply(ri, rs) == 1 && g_cfgTextureEdges, "texture edges on");
    ini(0, 0, 0, 0);
    CHECK(ls_apply(ri, rs) == 1 && !g_cfgTextureEdges, "texture edges default off");

    /* live changes, clamped */
    ini("Interface.CursorSize=900", "Fixes.HudCompass=1", "Interface.Hud=center", "Display.MaxAspect=16:9");
    g_log[0] = 0; n = ls_apply(ri, rs);
    CHECK(n == 3, "three changes applied, MaxAspect not read (%d)", n);
    CHECK(g_cfgCursor == 600, "CursorSize clamped to 600 (%d)", g_cfgCursor);
    CHECK(g_cfgHudCompass == 1 && g_cfgHud == 3 && g_cfgWideBar == 0, "compass on, HUD centre");
    CHECK(g_cfgMaxAspect == 0 && !ls_is_live("Display", "MaxAspect"), "MaxAspect hidden: not read, not live (2026-12-26; only with -DSBM_MAXASPECT)");
    CHECK(strstr(g_log, "[Fixes] HudCompass 0 -> 1 (live)") != 0, "logged: %s", g_log);

    g_keep = "Display.MaxAspect=16:9";
    /* the same file again: nothing new */
    n = ls_apply(ri, rs);
    CHECK(n == 0, "applying the same values again changes nothing (%d)", n);

    /* a part not set up at start: the change waits */
    have_wrap = 0;
    ini("Interface.CursorSize=900", "Fixes.HudCompass=1", "Interface.Hud=center", "FontFixes.DescriptionSpacing=0");
    g_log[0] = 0; n = ls_apply(ri, rs);
    CHECK(n == 0 && g_lsLater == 1 && g_cfgDescSpacing == 1, "DescriptionSpacing waits without its hooks (%d, %d)", n, g_lsLater);
    CHECK(strstr(g_log, "applies at the next start") != 0, "logged as next start");
    have_wrap = 1;
    n = ls_apply(ri, rs);
    CHECK(n == 1 && g_cfgDescSpacing == 0, "with its hooks it changes (%d)", n);

    /* no layout in this process: the layout's settings wait */
    have_ui = 0;
    ini("Interface.CursorSize=150", "Interface.Hud=right", "Fixes.HudCompass=1", "FontFixes.DescriptionSpacing=0");
    n = ls_apply(ri, rs);
    CHECK(n == 0 && g_cfgCursor == 600 && g_cfgHud == 3 && g_lsLater >= 2, "layout off at start: nothing live (%d, %d)", n, g_lsLater);
    have_ui = 1;

    /* Stock: nothing live */
    g_cfgStock = 1;
    n = ls_apply(ri, rs);
    CHECK(n == 0 && g_cfgCursor == 600, "Stock: nothing applied");
    g_cfgStock = 0;

    /* every table entry: default within its range, a distinct key */
    { int i, j;
      for (i = 0; i < LS_N; i++) {
          CHECK(ls_ints[i].def >= ls_ints[i].lo && ls_ints[i].def <= ls_ints[i].hi, "[%s] %s default in range", ls_ints[i].sec, ls_ints[i].key);
          for (j = i + 1; j < LS_N; j++) CHECK(strcmp(ls_ints[i].key, ls_ints[j].key) || strcmp(ls_ints[i].sec, ls_ints[j].sec), "duplicate %s", ls_ints[i].key);
      } }

    if (fails) { printf("%d failure(s)\n", fails); return 1; }
    printf("LIVE SETTINGS PASSED\n");
    return 0;
}
