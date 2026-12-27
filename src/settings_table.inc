/* settings_table.inc - the settings table (LAUNCHER_PLAN 6.4, phase 2, 2026-12-13): every page and row
 * of the in-game settings menu (settings_menu.inc) and the launcher's settings tabs (src/launcher/), so the
 * two can never disagree. Plain C, no Windows calls: rows (sm_pages), the [Text] size keys (st_text, the
 * same keys and parents as ts_key in font_places.inc; tests/menu checks it), choice options (sm_opt*),
 * labels from keys (sm_pretty), the size a text row stands for (sm_eff) and a row's description from the
 * comments above its key in SoulbringerModern.ini (sm_desc_*). Needs DWORD. */


#define SM_MIN   50              /* text sizes, as ts_clamp */
#define SM_MAX   600

/* the size a row stands for: its own value if set, else its parent's, ...; 100 if none (ts_pct) */
#define ST_JTITLES     9         /* JournalTitles unset: 1.5 times Journal (as TS_JTITLES, font_places.inc; tests/menu checks the row) */
#define ST_JTITLES_PCT 150
#include "text_presets.inc"      /* [Text] Preset: the ready-made sets (ST_PRESET's options) */
static int sm_eff(const int* val, const signed char* par, int i) {
    int own = i, v;
    for (; i >= 0; i = par[i]) if (val[i] > 0) break;
    v = i < 0 ? 100 : val[i] < SM_MIN ? SM_MIN : val[i] > SM_MAX ? SM_MAX : val[i];
    if (own == ST_JTITLES && i != own) { v = v * ST_JTITLES_PCT / 100; if (v > SM_MAX) v = SM_MAX; }
    return v;
}
/* depth of row i in the tree (0 = Size) */
static int sm_depth(const signed char* par, int i) {
    int d = 0;
    for (i = par[i]; i >= 0 && d < 8; i = par[i]) d++;
    return d;
}

/* a settings key as a label: "MainMenu" -> "Main menu", "HudLabels" -> "HUD labels" */
static void sm_pretty(const char* k, char* out, int n) {
    int i, o = 0;
    for (i = 0; k[i] && o < n - 2; i++) {
        char c = k[i];
        if (i && c >= 'A' && c <= 'Z' && k[i - 1] >= 'a' && k[i - 1] <= 'z') { out[o++] = ' '; c = (char)(c + 32); }
        out[o++] = c;
    }
    out[o] = 0;
    if (out[0] == 'H' && out[1] == 'u' && out[2] == 'd' && (out[3] == ' ' || !out[3])) { out[1] = 'U'; out[2] = 'D'; }
}

/* ---- the info area (LAUNCHER_PLAN 12.10, step C2): a setting's description is the comment block
   above its key in the player's SoulbringerModern.ini, fed one line at a time (nothing allocated, no
   file buffer kept). A block starts at a comment after a blank line (or after a section, a key, a
   "; ===" or "; ---" rule) and runs to the key; its lines are kept with their indentation. */
#define SM_DESCN 1024
typedef struct { const char* sec; const char* key; char sect[32]; char cur[SM_DESCN]; int curn, blank, found; } SmDesc;
static void sm_desc_begin(SmDesc* d, const char* sec, const char* key) {
    d->sec = sec; d->key = key; d->sect[0] = 0; d->cur[0] = 0; d->curn = 0; d->blank = 1; d->found = 0;
}
static int sm_ieq(const char* a, int n, const char* b) {   /* a[0..n) == b, case ignored */
    int k;
    for (k = 0; k < n && b[k] && ((a[k] | 0x20) == (b[k] | 0x20)); k++) ;
    return k == n && !b[k];
}
/* one line of the file (s, n chars, no line end); once the key is found d->cur holds its block */
static void sm_desc_line(SmDesc* d, const char* s, int n) {
    int i = 0, j;
    if (d->found) return;
    while (n > 0 && (s[n - 1] == '\r' || s[n - 1] == ' ' || s[n - 1] == '\t')) n--;
    while (i < n && (s[i] == ' ' || s[i] == '\t')) i++;
    if (i == n) { d->blank = 1; return; }
    if (s[i] == '[') {
        int k = 0;
        for (i++; i < n && s[i] != ']' && k < (int)sizeof d->sect - 1; i++) d->sect[k++] = s[i];
        d->sect[k] = 0; d->curn = 0; d->cur[0] = 0; d->blank = 1;
        return;
    }
    if (s[i] == ';' || s[i] == '#') {
        i++;
        if (i < n && s[i] == ' ') i++;
        if (n - i >= 3 && ((s[i] == '=' && s[i + 1] == '=' && s[i + 2] == '=') || (s[i] == '-' && s[i + 1] == '-' && s[i + 2] == '-'))) {
            d->curn = 0; d->cur[0] = 0; d->blank = 0; return;   /* a rule or a "--- Menus ---" header */
        }
        if (d->blank) d->curn = 0;
        d->blank = 0;
        if (d->curn && d->curn < SM_DESCN - 1) d->cur[d->curn++] = '\n';
        for (; i < n && d->curn < SM_DESCN - 1; i++) d->cur[d->curn++] = s[i];
        d->cur[d->curn] = 0;
        return;
    }
    for (j = i; j < n && s[j] != '=' && s[j] != ' ' && s[j] != '\t'; j++) ;   /* a key line */
    {
        int k = 0; while (d->sect[k]) k++;
        if (d->sec && d->key && sm_ieq(d->sect, k, d->sec) && sm_ieq(s + i, j - i, d->key)) { d->found = 1; return; }
    }
    d->curn = 0; d->cur[0] = 0; d->blank = 0;
}
static int sm_isword(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == ':' || c == '/'; }
/* the text the info area shows from a block: joined into one line (spaces collapsed), a leading
   "Key:" or "Key (...):" left out, the first letter a capital. For a choice (val its value, shown its
   name) a line "  <val> = ..." in the block and the lines continuing it give "Shown: ..." instead. */
static int sm_desc_text(const char* b, const char* key, const char* val, const char* shown, char* out, int n) {
    int o = 0, sp = 0, i, kl = 0, start = 0, end = -1;
    if (!b || !b[0]) { out[0] = 0; return 0; }
    if (val && val[0]) {         /* find "<val> =" at the start of a line */
        int vl = 0, ln = 0;
        while (val[vl]) vl++;
        for (ln = 0; b[ln]; ) {
            int a = ln, ind, e;
            while (b[a] == ' ') a++;
            ind = a - ln;
            for (e = a; sm_isword(b[e]) || b[e] == '-'; e++) ;
            if (e - a == vl && sm_ieq(b + a, vl, val)) {
                int q = e; while (b[q] == ' ') q++;
                if (b[q] == '=') {
                    int nx;
                    start = q + 1;
                    /* continuation: following lines indented deeper than the value, not "<word> =" */
                    for (nx = q; b[nx] && b[nx] != '\n'; nx++) ;
                    end = nx;
                    while (b[nx] == '\n') {
                        int a2 = nx + 1, e2, q2;
                        while (b[a2] == ' ') a2++;
                        for (e2 = a2; sm_isword(b[e2]) || b[e2] == '-'; e2++) ;
                        q2 = e2; while (b[q2] == ' ') q2++;
                        if (a2 - (nx + 1) <= ind || (e2 > a2 && b[q2] == '=')) break;
                        for (nx = a2; b[nx] && b[nx] != '\n'; nx++) ;
                        end = nx;
                    }
                    break;
                }
            }
            while (b[ln] && b[ln] != '\n') ln++;
            if (b[ln]) ln++;
        }
        if (end >= 0 && shown) {
            for (i = 0; shown[i] && o < n - 3; i++) out[o++] = shown[i];
            out[o++] = ':'; sp = 1;
        }
    }
    if (end < 0) {               /* the whole block; a leading "Key:" / "Key (...):" left out */
        end = 0; while (b[end]) end++;
        while (key && key[kl]) kl++;
        if (kl && sm_ieq(b, kl, key)) {
            int q = kl;
            if (b[q] == ' ' && b[q + 1] == '(') { while (b[q] && b[q] != ')' && b[q] != '\n') q++; if (b[q] == ')') q++; }
            if (b[q] == ':') start = q + 1;
        }
    }
    for (i = start; i < end && o < n - 1; i++) {
        char c = b[i] == '\n' || b[i] == '\t' ? ' ' : b[i];
        if (c == ' ') { sp = o > 0; continue; }
        if (sp && o < n - 2) out[o++] = ' ';
        sp = 0;
        out[o++] = c;
    }
    out[o] = 0;
    if (out[0] >= 'a' && out[0] <= 'z') out[0] = (char)(out[0] - 32);
    return o;
}

/* choice rows' option lists: "value=Shown|value=Shown|value" ('=' and the name may be left out: the
   value is shown). Option i: its value and shown name; 0 when there is no option i. */
static int sm_opt(const char* o, int i, char* val, int vn, char* disp, int dn) {
    const char* s;
    int v = 0, d = 0;
    if (!o) return 0;
    for (; i > 0 && *o; o++) if (*o == '|') i--;
    if (i > 0 || !*o) return 0;
    for (s = o; *o && *o != '|' && *o != '='; o++) if (v < vn - 1) val[v++] = *o;
    val[v] = 0;
    if (*o == '=') s = o + 1;                        /* the shown name follows '=' */
    for (; *s && *s != '|' && (*s != '=' || s > o); s++) if (d < dn - 1) disp[d++] = *s;
    disp[d] = 0;
    return 1;
}
static int sm_opt_count(const char* o) {
    int n = 1;
    if (!o || !*o) return 0;
    for (; *o; o++) if (*o == '|') n++;
    return n;
}
/* the option whose value is s (case and spaces around it ignored); -1 none */
static int sm_opt_find(const char* o, const char* s) {
    char v[24], d[40]; int i, a, b, k;
    for (a = 0; s[a] == ' '; a++) ;
    for (b = a; s[b]; b++) ;
    while (b > a && s[b - 1] == ' ') b--;
    for (i = 0; sm_opt(o, i, v, sizeof v, d, sizeof d); i++) {
        for (k = 0; a + k < b && v[k] && ((s[a + k] | 0x20) == (v[k] | 0x20)); k++) ;
        if (a + k == b && !v[k]) return i;
    }
    return -1;
}

/* ---- the pages (LAUNCHER_PLAN 12.10). A new page or setting is an entry here; the strip, keys,
   saving and drawing work from the table. Kinds (12.10, step C1): 'h' a heading, 's' a slider
   (lo..hi, step, unit '%' / 'p' px / 's' seconds / 'M' MB), 'w' a switch (0 / 1), 'c' a choice (opts; def =
   the default's index). Whether a row applies live or at the next start is not in the table: it
   comes from live_settings.inc (ls_is_live), so the two can never disagree. */
typedef struct { const char* section; const char* key; const char* label; char kind; short lo, hi, def, step; char unit; char flags; const char* opts; char file; const char* desc; } SmRowDef;
#define SM_EXP 1                 /* flags: tagged "experimental" in the info area (C2) */
#define SM_NAMEV 2               /* flags (About): the info area's name is "label: text" (the Version row: "Version: " SBM_VERSION) */
/* file (M2d D2): 0 = SoulbringerModern.ini, SM_DXW = dxwrapper.ini in the game folder (DXWrapper's own
   settings: read at its start, so "next start"; that file has no comment above each key, so such a
   row brings its description, desc, in the ini comments' form: lines joined by '\n', "  <value> = ..."
   lines for a choice's options) */
#define SM_DXW 'x'
typedef struct { const char* name; const SmRowDef* rows; int n; } SmPage;      /* rows 0: the [Text] sizes */
#define SM_HEAD(l)                         { 0, 0, l, 'h', 0, 0, 0, 0, 0, 0, 0 }
#define SM_SL(sec, key, l, lo, hi, def, step, unit, fl) { sec, key, l, 's', lo, hi, def, step, unit, fl, 0 }
#define SM_SW(sec, key, l, def, fl)        { sec, key, l, 'w', 0, 1, def, 1, 0, fl, 0 }
#define SM_CH(sec, key, l, def, fl, opts)  { sec, key, l, 'c', 0, 0, def, 1, 0, fl, opts }
/* an About row (2026-12-11, user): a name and a short text on the right (opts), its details in the info
   area (desc); no setting, nothing to change; Up/Down and the mouse select it like any row */
#define SM_AB(l, val, desc)                { 0, 0, l, 'a', 0, 0, 0, 0, 0, 0, val, 0, desc }
#define SM_ABV(l, val, desc)               { 0, 0, l, 'a', 0, 0, 0, 0, 0, SM_NAMEV, val, 0, desc }
#ifndef SBM_VERSION
#define SBM_VERSION "?"
#endif
#define SM_XSW(sec, key, l, def, fl, desc)       { sec, key, l, 'w', 0, 1, def, 1, 0, fl, 0, SM_DXW, desc }
#define SM_XCH(sec, key, l, def, fl, opts, desc) { sec, key, l, 'c', 0, 0, def, 1, 0, fl, opts, SM_DXW, desc }
/* a slider's number as shown: "300 %", "8 px", "5 s", "64 MB" (glyphs from SM_DIGITS) */
static const char* sm_ufmt(char u) { return u == 'p' ? "%d px" : u == 's' ? "%d s" : u == 'M' ? "%d MB" : "%d %%"; }
/* M2d D2 (LAUNCHER_PLAN 12.12): [Display] Mode (ours, the display module) and DXWrapper's [d3d9] options
   (its wiki, Configuration page; defaults as the shipped third_party/dxwrapper/dxwrapper.ini). Not
   offered: LimitPerFrameFPS (60 required), SingleProcAffinity (required), the compatibility settings. */
static const SmRowDef sm_rows_graphics[] = {
    SM_HEAD("Display"),
    SM_CH("Display", "Mode",              "Display mode", 0, 0, "borderless=Borderless|windowed=Windowed|exclusive=Exclusive"),
    SM_HEAD("DXWrapper"),
    SM_XCH("d3d9", "AntiAliasing",        "Anti-aliasing", 0, SM_EXP, "0=Off|1=Highest|2=2x|4=4x|8=8x|16=16x",
           "AntiAliasing: smooths jagged edges (DXWrapper, dxwrapper.ini). Highest = the most your graphics card\n"
           "supports. Can cause flickering or missing surfaces in some games; costs frame rate."),
    SM_XCH("d3d9", "AnisotropicFiltering", "Anisotropic filtering", 0, 0, "0=Off|1=Highest|2=2x|4=4x|8=8x|16=16x",
           "AnisotropicFiltering: sharper textures seen at an angle (DXWrapper, dxwrapper.ini). Highest = the\n"
           "most your graphics card supports. DXWrapper notes it may have little effect; costs frame rate on\n"
           "integrated graphics."),
    SM_XSW("d3d9", "EnableVSync",         "V-sync", 1, 0,
           "EnableVSync: waits for the screen's refresh before showing each frame, so the picture never tears\n"
           "(DXWrapper, dxwrapper.ini). Off can feel more responsive but may tear."),
    SM_XCH("d3d9", "ShowFPSCounter",      "FPS counter", 0, 0, "0=Off|1=Top left|2=Top right|3=Bottom right|4=Bottom left",
           "ShowFPSCounter: shows the frames per second in a corner of the screen (DXWrapper, dxwrapper.ini).\n"
           "The game is held at 60."),
};
static const SmRowDef sm_rows_interface[] = {
    SM_HEAD("Screens"),
    SM_SW("Interface", "Layout",         "Menus at 4:3", 1, 0),
    SM_SW("Interface", "WideMenus",      "Widescreen menus", 1, SM_EXP),
    SM_CH("Interface", "Hud",            "HUD layout", 2, SM_EXP, "split=Split|right=Right|extended=Extended|center=Center|stretched=Stretched"),
    SM_SL("Interface", "HudOpacity",     "HUD opacity", 0, 100, 100, 10, '%', SM_EXP),   /* while the mouse is away: 100 solid, 0 hidden (HUD_FADE_PLAN 2H/2F) */
    SM_SL("Interface", "HudFadeTime",    "HUD fade time", 25, 400, 100, 25, '%', SM_EXP),
    SM_SL("Interface", "CompassSize",    "Compass size", 50, 200, 100, 5, '%', 0),   /* percent of its 4:3 size; 135 is about the larger compass of 16:9 before 2026-12-25 */   /* the delay and fade, percent of 0.3 s + 0.4 s (HUD_FADE_PLAN phase 3) */
    SM_SL("Display", "Brightness",     "Brightness", 10, 300, 100, 5, '%', 0),   /* also F2 / F3 in the game (brightness.inc) */
    SM_HEAD("Mouse"),
    SM_SL("Interface", "CursorSize",     "Cursor size", 50, 600, 100, 10, '%', 0),
    SM_SL("Interface", "MouseSpeed",     "Mouse speed", 10, 800, 100, 10, '%', 0),
    SM_SW("Interface", "MouseSpeedFollowsScreen", "Speed follows screen", 0, 0),
    SM_SL("Interface", "CameraSpeed",    "Camera speed", 10, 800, 100, 10, '%', 0),
    SM_SW("Interface", "DragScrollBar",  "Drag scroll bars", 1, SM_EXP),
    SM_SL("Interface", "DragGrabMargin", "Grab margin",  0,  40,   8,  2, 'p', 0),
    SM_SW("Interface", "ChoiceHighlight", "Highlight chosen reply", 1, SM_EXP),
    SM_HEAD("Settings menu"),
    SM_CH("Interface", "MenuKey",        "Menu key", 10, SM_EXP, "0=Off|F1|F2|F3|F4|F5|F6|F7|F8|F9|F10|F11|F12"),
    SM_HEAD("Language"),
    SM_CH("Interface", "Subtitles",      "Subtitles", 0, 0, "english=English|french=French|german=German|italian=Italian|spanish=Spanish|dutch=Dutch"),   /* the display module reads it (LAUNCHER_PLAN 13) */
    SM_CH("Interface", "Voices",         "Voices", 0, 0, "english=English|french=French|german=German|italian=Italian|spanish=Spanish|dutch=Dutch"),   /* voices.inc */
};
static const SmRowDef sm_rows_fontfixes[] = {
    SM_HEAD("All fonts"),
    SM_SW("FontFixes", "WideTextLines",        "Wide text lines", 1, SM_EXP),
    SM_SW("FontFixes", "DescriptionSpacing",   "Description spacing", 1, SM_EXP),
    SM_SW("FontFixes", "JournalSpacing",       "Journal spacing", 1, SM_EXP),
    SM_SW("FontFixes", "EvenLetterHeights",    "Even letter heights", 1, SM_EXP),
    SM_SW("FontFixes", "HideSpaceQuads",       "Hide space lines", 1, 0),
    SM_HEAD("Menu font"),
    SM_SW("FontFixes", "MenuQTail",            "Q tail", 1, 0),
    SM_SW("FontFixes", "MenuSpacing",          "Menu spacing", 1, SM_EXP),
    SM_HEAD("Interface font"),
    SM_SW("FontFixes", "InterfaceSpacing",     "Interface spacing", 1, SM_EXP),
    SM_HEAD("Names and tooltips"),
    SM_SW("FontFixes", "NamesTooltipsSpacing", "Names spacing", 1, SM_EXP),
};
static const SmRowDef sm_rows_fixes[] = {
    SM_HEAD("Game"),
    SM_SW("Fixes", "PathfindingFix",   "Pathfinding fix", 1, SM_EXP),
    SM_SW("Fixes", "LongText",         "Long text", 1, SM_EXP),
    SM_SW("Fixes", "ScrollThumbOnTop", "Scroll thumb on top", 1, SM_EXP),
    SM_HEAD("World"),
    SM_SW("Fixes", "TextureEdges",     "Clean texture edges", 0, SM_EXP),
    SM_SW("Fixes", "SharpMovementTrail", "Sharp movement trail", 0, SM_EXP),
    SM_SW("Fixes", "SharpPlayer",      "Sharp player", 0, SM_EXP),
    SM_SW("Fixes", "SharpNPCs",        "Sharp NPCs", 0, SM_EXP),
};
/* the HUD and menu screens' fixes (2026-12-24: one Fixes page of 20 rows did not fit the menu's
   texture at full size, so its text blurred; split in two) */
static const SmRowDef sm_rows_hudfixes[] = {
    SM_HEAD("HUD"),
    SM_SW("Fixes", "HudOrbTops",       "Sharp orb tops", 1, SM_EXP),
    SM_SW("Fixes", "HudTexels",        "HUD pixels lined up", 1, SM_EXP),
    SM_SW("Fixes", "MenuTexels",       "Menu pixels lined up", 1, SM_EXP),
    SM_SW("Fixes", "MenuHudOrbs",      "Sharp menu orbs", 1, SM_EXP),
    SM_SW("Fixes", "MenuButtons",      "Centred stat buttons", 1, SM_EXP),
    SM_SW("Fixes", "ItemNumbers",      "Item numbers in front", 1, SM_EXP),
    SM_SW("Fixes", "HudCompass",       "Sharp compass", 0, SM_EXP),
    SM_SW("Fixes", "SharpCursor",    "Sharp cursor", 0, SM_EXP),
    SM_SW("Fixes", "OptionsScreen",    "Sharp options screen", 0, SM_EXP),
    SM_SW("Fixes", "DialogBoxes",      "Sharp dialog boxes", 1, SM_EXP),
};
/* M2d D1 (LAUNCHER_PLAN 12.12): read at the game's texture creation (texture_hd.inc th_config), so all
   "next start"; ranges as th_config clamps them; PackDir (a folder path) is not offered */
static const SmRowDef sm_rows_textures[] = {
    SM_HEAD("HD texture pack"),
    SM_SW("Textures", "Interface",  "Interface textures", 1, 0),
    SM_SW("Textures", "Hud",        "HUD textures", 1, 0),        /* tpage73-77 (textures_hud.txt) and the extended bar in HD; 2026-12-26 */
    SM_SW("Textures", "Portraits",  "Portrait textures", 0, 0),   /* data\ports\ (textures_portraits.txt); user, 2026-12-26: off by default */
    SM_SW("Textures", "World",      "World textures", 1, 0),
    SM_HEAD("Quality"),
    SM_CH("Textures", "MaxSize",    "Largest size", 1, 0, "1024|2048|4096"),
    SM_SW("Textures", "Compress",   "Compressed", 1, 0),
    SM_SW("Textures", "FullColor",  "Full color textures", 0, SM_EXP),
    SM_HEAD("Memory and loading"),
    SM_SL("Textures", "CacheMB",    "Memory cache", 0, 1024,  64, 16, 'M', 0),
    SM_SW("Textures", "DiskCache",  "Disk cache", 1, 0),
    SM_SL("Textures", "ReserveMB",  "Memory kept free", 0, 1024, 384, 32, 'M', 0),
};
static const SmRowDef sm_rows_sound[] = {
    SM_HEAD("EAX"),
    SM_SL("Sound", "EaxNotice",     "EAX message", 0, 60, 5, 1, 's', 0),
};
/* About (2026-12-11, user: a short explanation of the mod and the credits; README "Credits") */
static const SmRowDef sm_rows_about[] = {
    SM_HEAD("Soulbringer Modern"),
    SM_ABV("Version", SBM_VERSION,   /* the info area's name: "Version: <SBM_VERSION>" (user, session 3860); always SBM_VERSION, never a written number (replay "release version") */
          "Makes Soulbringer (Gremlin Interactive / Infogrames, 2000) run well on modern Windows PCs and widescreen monitors. "
          "A drop-in DLL for your own copy: the game's files are not changed, and it contains no game code, art or data."),
    SM_AB("Made by", "Claude (Anthropic) and Exo-MDR-CD2000",
          "Written by Claude (Anthropic), directed and play-tested by Exo-MDR-CD2000. Inspired by requiem-modern."),
    SM_AB("Home page", "github.com/Exo-MDR-CD2000/soulbringer-modern",
          "Releases, the change log, the settings reference and the source code. Report problems there."),
    SM_HEAD("Bundled"),   /* one row per credit, the fonts in one (session 20180: a row each did not fit the texture) */
    SM_AB("DXWrapper", "Elisha Riedlinger",
          "DXWrapper (github.com/elishacloud/dxwrapper) runs the game's DirectDraw and Direct3D 7 on Direct3D 9. Bundled unmodified."),
    SM_AB("DSOAL, OpenAL Soft", "Chris Robinson (kcat)",
          "DSOAL and OpenAL Soft (github.com/kcat) give the game its EAX sound on modern Windows. By Chris Robinson and contributors, "
          "GNU LGPL; bundled unmodified, source with each release."),
    SM_AB("Fonts", "Cardo, Montserrat, Eagle Lake, MedievalSharp",
          "SIL Open Font License: Cardo by David J. Perry, Montserrat by the Montserrat Project Authors, Eagle Lake by Astigmatic "
          "(as Soulbringer Uncial), MedievalSharp by wmk69. Soulbringer Text and Credits: upscaled from the game's fonts."),
    SM_HEAD("Thanks"),
    SM_AB("HD textures", "HelloKittyDeathMachine", "HelloKittyDeathMachine for the HD Textures pack (Nexus Mods), whose format the HD textures build on."),
    SM_AB("Pathfinding", "UCyborg", "UCyborg, whose Better DirectX Compatibility Patch showed that the game's own pathfinding gets Allis's path right."),
    SM_AB("Compatibility patch", "GOG", "GOG for the 2012 compatibility patch shipped with the game."),
};
#define SM_PAGE(name, rows) { name, rows, (int)(sizeof rows / sizeof rows[0]) }
static const SmPage sm_pages[] = {
    SM_PAGE("Graphics", sm_rows_graphics),
    SM_PAGE("Interface", sm_rows_interface),
    { "Text", 0, 0 },
    SM_PAGE("Font fixes", sm_rows_fontfixes),
    SM_PAGE("Fixes", sm_rows_fixes),
    SM_PAGE("HUD fixes", sm_rows_hudfixes),
    SM_PAGE("Textures", sm_rows_textures),
    SM_PAGE("Sound", sm_rows_sound),
    SM_PAGE("About", sm_rows_about),
};
#define SM_NPAGES     ((int)(sizeof sm_pages / sizeof sm_pages[0]))

/* the [Text] sizes (the Text page): key and parent, in ts_key's order (font_places.inc; checked by
   tests/menu/test_settings_menu.c), and a label where the key made readable is not the name (0: sm_pretty) */
typedef struct { const char* key; signed char parent; const char* label; } StText;
static const StText st_text[] = {
    { "Size", -1 }, { "Tooltips", 0 }, { "Menus", 0 }, { "MainMenu", 2 }, { "SaveList", 2 }, { "Options", 2 },
    { "Screens", 0 }, { "Character", 6 }, { "Journal", 6 }, { "JournalTitles", 8 }, { "Map", 6 }, { "Credits", 6 },
    { "SpellCombo", 6, "Spell/Combo" }, { "Game", 0 },
    { "Conversations", 13 }, { "HudLabels", 13 }, { "Names", 13 }, { "Messages", 13 }, { "PlaceNames", 13 },
    { "CombatNumbers", 13 },
};
#define ST_NTEXT ((int)(sizeof st_text / sizeof st_text[0]))
/* the Text page's row over them: the presets (options in tp_name's order: tests/menu) */
#define SM_CHD(sec, key, l, def, fl, opts, desc) { sec, key, l, 'c', 0, 0, def, 1, 0, fl, opts, 0, desc }
static const SmRowDef st_preset_row = SM_CHD("Text", "Preset", "Presets", 4, 0, "Original|FHD|QHD|UHD|Custom",
    /* its own description: an ini from before the presets has none */
    "Preset: ready-made sizes for every kind of text.\n"
    "  Original = every kind of text at the game's own size, as released.\n"
    "  FHD = every kind of text sized for a 1920 x 1080 screen. Your own sizes stay under Custom.\n"
    "  QHD = every kind of text sized for a 2560 x 1440 screen. Your own sizes stay under Custom.\n"
    "  UHD = every kind of text sized for a 3840 x 2160 screen. Your own sizes stay under Custom.\n"
    "  Custom = your own sizes, set in the groups. Base size is for text that has no size of its own.");

