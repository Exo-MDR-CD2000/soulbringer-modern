/* tests/menu/test_settings_menu.c - plain-C part of src/settings_menu.inc (sm_*): the size a row
   shows, steps, depth in the tree, held-key repeat. Run by tests/replay/replay.py. */
#include <stdio.h>
#include <string.h>
typedef unsigned long DWORD;
#define SM_TEST
#include "settings_menu.inc"

static int fails;
static float tw_linear(int em, void* c) { (void)c; return em * 10.0f; }   /* a label 10 em wide */
static float tw_sub(const char* s, int n, void* c) { (void)s; (void)c; return n * 10.0f; }   /* 10 px a letter */
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(int argc, char** argv) {
    /* Size <- Menus <- MainMenu, Size <- Game <- Tooltips */
    static const signed char par[5] = { -1, 0, 1, 0, 3 };
    int val[5] = { 0, 0, 0, 0, 0 };
    DWORD k[2] = { 0, 0 };
    CHECK(sm_eff(val, par, 2) == 100, "nothing set: the game's size");
    val[0] = 150;
    CHECK(sm_eff(val, par, 2) == 150 && sm_eff(val, par, 4) == 150, "everything follows Size");
    val[1] = 200;
    CHECK(sm_eff(val, par, 2) == 200 && sm_eff(val, par, 4) == 150, "MainMenu follows Menus, Tooltips Size");
    val[2] = 20;  CHECK(sm_eff(val, par, 2) == SM_MIN, "own size clamped low");
    val[2] = 900; CHECK(sm_eff(val, par, 2) == SM_MAX, "own size clamped high");
    CHECK(sm_stepr(0, 150, 10, SM_MIN, SM_MAX) == 160, "from follows: starts at the size it follows");
    CHECK(sm_stepr(120, 150, -10, SM_MIN, SM_MAX) == 110, "own size stepped");
    CHECK(sm_stepr(55, 100, -10, SM_MIN, SM_MAX) == SM_MIN && sm_stepr(595, 100, 10, SM_MIN, SM_MAX) == SM_MAX, "steps clamped");
    CHECK(sm_depth(par, 0) == 0 && sm_depth(par, 1) == 1 && sm_depth(par, 2) == 2, "depth");
    CHECK(sm_key(k, 1, 1000) == 1, "fires when pressed");
    CHECK(sm_key(k, 1, 1100) == 0, "not again at once");
    CHECK(sm_key(k, 1, 1000 + SM_REPEAT_MS) == 1, "repeats after the delay");
    CHECK(sm_key(k, 1, 1000 + SM_REPEAT_MS + 10) == 0 && sm_key(k, 1, 1000 + SM_REPEAT_MS + SM_RATE_MS) == 1, "then at the rate");
    CHECK(sm_key(k, 0, 5000) == 0 && k[0] == 0 && sm_key(k, 1, 5001) == 1, "let go, pressed again");
    {
        char b[32]; int x, y, n; SmPack p[1];
        sm_pretty("MainMenu", b, sizeof b); CHECK(!strcmp(b, "Main menu"), "label %s", b);
        sm_pretty("HudLabels", b, sizeof b); CHECK(!strcmp(b, "HUD labels"), "label %s", b);
        sm_pretty("CombatNumbers", b, sizeof b); CHECK(!strcmp(b, "Combat numbers"), "label %s", b);
        sm_pretty("Size", b, sizeof b); CHECK(!strcmp(b, "Size"), "label %s", b);
        sm_pack_init(p);
        CHECK(sm_pack(p, 600, 60, &x, &y) && x == SM_PRE_X && y == 96, "first strip beside the frame art (%d, %d)", x, y);
        CHECK(sm_pack(p, 200, 60, &x, &y) && x == SM_PRE_X && y == 168, "the second shelf there when the first is full (%d, %d)", x, y);
        CHECK(sm_pack(p, 400, 80, &x, &y) && x == 0 && y == SM_TXT_Y, "too tall for them: a shelf at the text rows (%d, %d)", x, y);
        CHECK(sm_pack(p, 300, 40, &x, &y) && x == SM_PRE_X + 202 && y == 168, "a small strip fills an earlier shelf first (%d, %d)", x, y);
        CHECK(sm_pack(p, 600, 80, &x, &y) && x == 402 && y == SM_TXT_Y, "then beside the tall one (%d, %d)", x, y);
        CHECK(sm_pack(p, 100, 81, &x, &y) && x == 0 && y == SM_TXT_Y + 82, "taller than every shelf: a new one under them (%d, %d)", x, y);
        CHECK(!sm_pack(p, SM_SIDE + 1, 10, &x, &y), "wider than the texture: no");
        for (n = 0; sm_pack(p, 1000, 100, &x, &y); n++) ;
        CHECK(n > 0 && n < 8, "stops at the texture's bottom (%d shelves)", n);
        CHECK(p->bottom <= SM_SIDE, "never past the bottom");
        /* the art and the EAX message keep their texels: no shelf reaches x < SM_PRE_X above SM_TXT_Y, nor rows 0-95 */
        CHECK(p->y[0] >= 96 && p->y[1] + p->h[1] <= SM_ART_Y + SM_QU_H + 1 && SM_PRE_X > SM_WHITE_X + 8 && SM_PRE_X > SM_SL_X + SM_SL_W, "beside the art, below the message");
        CHECK(sm_col(255, 0xFFFFFF) == 0xFF7F7F7Fu && sm_col(200, 0xECC46E) == 0xC8766237u, "vertex colours halved (renderer doubles them)");
        CHECK(sm_knob_xr(SM_MIN, SM_MIN, SM_MAX, 0, 500, 30, 30) == 30 && sm_knob_xr(SM_MAX, SM_MIN, SM_MAX, 0, 500, 30, 30) == 440, "knob at the ends for 50 and 600");
    }
    /* other rows (M2c): their own range and step; 0 is a value there, not "follows" */
    CHECK(sm_stepr(8, 8, -2, 0, 40) == 6 && sm_stepr(1, 1, -2, 0, 40) == 0 && sm_stepr(39, 39, 2, 0, 40) == 40, "px row stepped and clamped 0-40");
    CHECK(sm_knob_xr(0, 0, 40, 0, 500, 30, 30) == 30 && sm_knob_xr(40, 0, 40, 0, 500, 30, 30) == 440 && sm_knob_xr(99, 0, 40, 0, 500, 30, 30) == 440, "knob for any range, clamped");
    /* the sliding tab strip */
    CHECK(sm_tab_win(0, 0, 2, 5) == 0 && sm_tab_win(1, 0, 2, 5) == 0, "fewer pages than room: never slides");
    CHECK(sm_tab_win(4, 0, 8, 5) == 0 && sm_tab_win(5, 0, 8, 5) == 1 && sm_tab_win(7, 0, 8, 5) == 3, "slides right to show the open page");
    CHECK(sm_tab_win(2, 3, 8, 5) == 2 && sm_tab_win(0, 3, 8, 5) == 0, "slides left to show the open page");
    CHECK(sm_tab_win(5, 3, 8, 5) == 3, "stays put while the open page is in view");
    CHECK(sm_tab_win(7, 9, 8, 5) == 3, "never past the last page");
    /* the page table */
    {
        int i, j, text = 0;
        CHECK(SM_NPAGES >= 2, "at least two pages");
        for (i = 0; i < SM_NPAGES; i++) {
            CHECK(sm_pages[i].name && sm_pages[i].name[0], "page %d named", i);
            if (!sm_pages[i].rows) { text++; continue; }
            CHECK(sm_pages[i].n > 0 && sm_pages[i].n <= SM_ROWS, "page %s rows", sm_pages[i].name);
            for (j = 0; j < sm_pages[i].n; j++) {
                const SmRowDef* r = &sm_pages[i].rows[j];
                char v[24], d[40];
                CHECK(r->kind == 'h' || r->kind == 's' || r->kind == 'w' || r->kind == 'c' || r->kind == 'a', "row %d of %s: kind", j, sm_pages[i].name);
                CHECK(r->label && r->label[0], "row %d of %s: label", j, sm_pages[i].name);
                if (r->kind == 'h') { CHECK(!r->key && j + 1 < sm_pages[i].n && sm_pages[i].rows[j + 1].kind != 'h', "heading %s: no key, a row under it", r->label); continue; }
                if (r->kind == 'a') {    /* About: no setting; a text on the right, details for the info area (three lines at most) */
                    CHECK(!r->section && !r->key && !r->file && r->opts && r->opts[0] && r->desc && strlen(r->desc) >= 15 && strlen(r->desc) <= 240,
                          "About row %s: no key, a text, a description of 15-240 characters (%d)", r->label, r->desc ? (int)strlen(r->desc) : -1);
                    continue;
                }
                CHECK(r->section && r->key, "row %s: section and key", r->label);
                if (r->kind == 's') {
                    CHECK(r->lo < r->hi && r->def >= r->lo && r->def <= r->hi && r->step > 0, "row %s range", r->key);
                    CHECK(r->unit == '%' || r->unit == 'p' || r->unit == 's' || r->unit == 'M', "row %s unit", r->key);
                } else if (r->kind == 'w') CHECK(r->lo == 0 && r->hi == 1 && (r->def == 0 || r->def == 1), "switch %s", r->key);
                else CHECK(sm_opt_count(r->opts) >= 2 && sm_opt(r->opts, r->def, v, sizeof v, d, sizeof d) && v[0] && d[0], "choice %s: options and default", r->key);
            }
        }
        CHECK(text == 1, "one Text page (the [Text] sizes)");
    }
    /* choice options (C1) */
    {
        static const char* o = "split=Split|right=Right|extended=Extended";
        static const char* a = "0=No limit|16:9|16:10";
        char v[24], d[40];
        CHECK(sm_opt_count(o) == 3 && sm_opt_count(a) == 3 && sm_opt_count("") == 0 && sm_opt_count(0) == 0, "option count");
        CHECK(sm_opt(o, 0, v, sizeof v, d, sizeof d) && !strcmp(v, "split") && !strcmp(d, "Split"), "option 0: %s / %s", v, d);
        CHECK(sm_opt(o, 2, v, sizeof v, d, sizeof d) && !strcmp(v, "extended") && !strcmp(d, "Extended"), "last option: %s / %s", v, d);
        CHECK(!sm_opt(o, 3, v, sizeof v, d, sizeof d), "no option 3");
        CHECK(sm_opt(a, 0, v, sizeof v, d, sizeof d) && !strcmp(v, "0") && !strcmp(d, "No limit"), "value 0 shown as a name: %s / %s", v, d);
        CHECK(sm_opt(a, 1, v, sizeof v, d, sizeof d) && !strcmp(v, "16:9") && !strcmp(d, "16:9"), "no '=': the value shown: %s / %s", v, d);
        CHECK(sm_opt(a, 2, v, 4, d, 4) && !strcmp(v, "16:") && !strcmp(d, "16:"), "cut to the buffer");
        CHECK(sm_opt_find(o, "Extended") == 2 && sm_opt_find(o, " right ") == 1 && sm_opt_find(o, "ext") == -1 && sm_opt_find(o, "") == -1, "find, case and spaces ignored");
        CHECK(sm_opt_find(a, "16:10") == 2 && sm_opt_find(a, "16:1") == -1 && sm_opt_find(a, "2.39") == -1, "find a ratio");
    }
    /* long labels made smaller to fit their room (C1 in-game test: they ran under the switches) */
    {
        CHECK(sm_fit_em(44, 29, 600, tw_linear, 0) == 44, "short enough: full size");
        CHECK(sm_fit_em(44, 29, 400, tw_linear, 0) == 40, "too long: the largest even step that fits (%d)", sm_fit_em(44, 29, 400, tw_linear, 0));
        CHECK(sm_fit_em(44, 29, 10, tw_linear, 0) == 29, "never below the floor");
        CHECK(SM_SX0 - SM_LGAP - 156 >= 500, "room for labels at full size (%d)", SM_SX0 - SM_LGAP - 156);
    }
    /* C3 layout: 88 % of 2160, 18 rows in view, every page fits them (no scrolling before C4), the info
       area under the rows, prompts above the bottom rail */
    {
        int i;
        CHECK(SM_H == 1900 && SM_VIS == 18, "panel %d high, %d rows in view", SM_H, SM_VIS);
        for (i = 0; i < SM_NPAGES; i++) CHECK(!sm_pages[i].rows || sm_pages[i].n <= SM_VIS, "page %s fits (%d rows)", sm_pages[i].name, sm_pages[i].n);
        CHECK(SM_TOP + SM_VIS * SM_RH + 20 <= SM_INFO_Y && SM_INFO_Y + SM_INFO_H <= SM_H - 30 * SM_FS + 6, "rows, info area and bottom rail in order");
        CHECK(SM_TOP >= SM_BY + SM_BARH + SM_TABH + 30, "rows under the tab strip's dots");
    }
    /* C4: the knob's value from its place (the inverse of sm_knob_xr, snapped to the step) and what
       the pointer is on */
    {
        float cw = 23 * SM_SS, kw = SM_KNOB_W, tabs[4] = { 300, 500, 500, 700 }, knob[6];
        char kind[6] = { 'h', 's', 'c', 'w', 's', 0 };
        int v, ok = 1, idx, h, rowy;
        for (v = 50; v <= 600; v += 10) if (sm_knob_val(sm_knob_xr(v, 50, 600, SM_SX0, SM_SX1, cw, kw), 50, 600, 10, SM_SX0, SM_SX1, cw, kw) != v) ok = 0;
        CHECK(ok, "knob place -> value -> place round trip, 50-600 in tens");
        CHECK(sm_knob_val(sm_knob_xr(237, 50, 600, SM_SX0, SM_SX1, cw, kw), 50, 600, 10, SM_SX0, SM_SX1, cw, kw) == 240, "snapped to the step of 10");
        CHECK(sm_knob_val(sm_knob_xr(7, 0, 32, SM_SX0, SM_SX1, cw, kw), 0, 32, 1, SM_SX0, SM_SX1, cw, kw) == 7, "step 1 (pixels): every value");
        CHECK(sm_knob_val(SM_SX0 - 500, 50, 600, 10, SM_SX0, SM_SX1, cw, kw) == 50 && sm_knob_val(SM_SX1 + 500, 50, 600, 10, SM_SX0, SM_SX1, cw, kw) == 600, "past the ends: clamped");
        knob[1] = knob[4] = sm_knob_xr(300, 50, 600, SM_SX0, SM_SX1, cw, kw); knob[0] = knob[2] = knob[3] = 0;
        rowy = SM_TOP + SM_RH / 2;
        CHECK(sm_hit(-5, 500, SM_PW, SM_H, tabs, 2, 0, 0, 0, 5, kind, knob, &idx) == SMH_OUT, "left of the panel: outside");
        CHECK(sm_hit(500, SM_H + 1, SM_PW, SM_H, tabs, 2, 0, 0, 0, 5, kind, knob, &idx) == SMH_OUT, "below: outside");
        CHECK(sm_hit(SM_PW - 128, SM_BY + 42, SM_PW, SM_H, tabs, 2, 0, 0, 0, 5, kind, knob, &idx) == SMH_CLOSE, "the close button");
        h = sm_hit(550, SM_BY + SM_BARH + 40, SM_PW, SM_H, tabs, 2, 1, 1, 0, 5, kind, knob, &idx);
        CHECK(h == SMH_TAB && idx == 2, "the second tab in view, pages from 1 (%d %d)", h, idx);
        CHECK(sm_hit(120, SM_BY + SM_BARH + 40, SM_PW, SM_H, tabs, 2, 1, 1, 0, 5, kind, knob, &idx) == SMH_PREV, "the left prompt when shown");
        CHECK(sm_hit(120, SM_BY + SM_BARH + 40, SM_PW, SM_H, tabs, 2, 0, 0, 0, 5, kind, knob, &idx) == SMH_IN, "... and nothing when not");
        CHECK(sm_hit(300, rowy, SM_PW, SM_H, tabs, 2, 0, 0, 0, 5, kind, knob, &idx) == SMH_IN && idx == 0, "a heading: no row");
        CHECK(sm_hit(knob[1] + 5, rowy + SM_RH, SM_PW, SM_H, tabs, 2, 0, 0, 0, 5, kind, knob, &idx) == SMH_KNOB && idx == 1, "a slider's knob");
        CHECK(sm_hit(knob[1] + 150, rowy + SM_RH, SM_PW, SM_H, tabs, 2, 0, 0, 0, 5, kind, knob, &idx) == SMH_ROW, "the rail away from the knob: only the row (no jump)");
        CHECK(sm_hit(SM_SX0 + 20, rowy + 2 * SM_RH, SM_PW, SM_H, tabs, 2, 0, 0, 0, 5, kind, knob, &idx) == SMH_LEFT && sm_hit(SM_SX1 - 20, rowy + 2 * SM_RH, SM_PW, SM_H, tabs, 2, 0, 0, 0, 5, kind, knob, &idx) == SMH_RIGHT, "a choice's arrows");
        CHECK(sm_hit(SM_SX0 + 50, rowy + 3 * SM_RH, SM_PW, SM_H, tabs, 2, 0, 0, 0, 5, kind, knob, &idx) == SMH_OFF && sm_hit(SM_SX0 + 170, rowy + 3 * SM_RH, SM_PW, SM_H, tabs, 2, 0, 0, 0, 5, kind, knob, &idx) == SMH_ON && idx == 3, "a switch's halves");
        CHECK(sm_hit(300, rowy + 5 * SM_RH, SM_PW, SM_H, tabs, 2, 0, 0, 0, 5, kind, knob, &idx) == SMH_IN, "under the last row: the panel");
    }
    /* the info area's description from the ini comments (C2) */
    {
        static const char* ini[] = {
            "; Soulbringer Modern settings", "", "; ====", "[Interface]", "; ====",
            "; 1 = menus at their original 4:3 shape", "; 0 = the original stretched menus.", "Layout=1", "",
            "; Where the HUD sits (with Layout=1):", ";   split     = bottom bar at the bottom center", ";   extended  = a native 16:9 HUD (experimental): the bottom bar",
            ";               is extended across the whole screen.", ";               Screens narrower than 16:9 get right instead.", ";   center    = the whole HUD together, centered", "Hud=extended", "",
            "; DragScrollBar (EXPERIMENTAL): drag the item description's", "; scroll bar.", "DragScrollBar=1", "",
            "[Text]", "; Text size, from 50 to 600:", ";   100 = the game's own", "", "Size=100",
            "; --- Menus ---", "; every menu below", "Menus=0", "Options=0", "[Fixes]", "; The fixes below are EXPERIMENTAL.", "", "; LongText: long text drawn whole.", "LongText=1\r", 0 };
        static SmDesc d; char out[300]; int k;
        #define DESC(sec, key) do { sm_desc_begin(&d, sec, key); for (k = 0; ini[k]; k++) sm_desc_line(&d, ini[k], (int)strlen(ini[k])); } while (0)
        DESC("Interface", "Layout"); sm_desc_text(d.cur, "Layout", 0, 0, out, sizeof out);
        CHECK(d.found && !strcmp(out, "1 = menus at their original 4:3 shape 0 = the original stretched menus."), "block above the key, joined: [%s]", out);
        DESC("Interface", "Hud"); sm_desc_text(d.cur, "Hud", "extended", "Extended", out, sizeof out);
        CHECK(!strcmp(out, "Extended: a native 16:9 HUD (experimental): the bottom bar is extended across the whole screen. Screens narrower than 16:9 get right instead."), "a choice: its value's line and continuation: [%s]", out);
        sm_desc_text(d.cur, "Hud", "center", "Center", out, sizeof out);
        CHECK(!strcmp(out, "Center: the whole HUD together, centered"), "the last value: [%s]", out);
        sm_desc_text(d.cur, "Hud", "right", "Right", out, sizeof out);
        CHECK(!strncmp(out, "Where the HUD sits", 18), "a value without a line: the whole block: [%s]", out);
        DESC("Interface", "DragScrollBar"); sm_desc_text(d.cur, "DragScrollBar", 0, 0, out, sizeof out);
        CHECK(!strcmp(out, "Drag the item description's scroll bar."), "\"Key (...):\" left out, capital: [%s]", out);
        DESC("Text", "Size"); sm_desc_text(d.cur, "Size", 0, 0, out, sizeof out);
        CHECK(!strcmp(out, "Text size, from 50 to 600: 100 = the game's own"), "a blank line before the key keeps the block: [%s]", out);
        DESC("Text", "Menus"); sm_desc_text(d.cur, "Menus", 0, 0, out, sizeof out);
        CHECK(!strcmp(out, "Every menu below"), "a \"---\" header is not part of it: [%s]", out);
        DESC("Text", "Options");
        CHECK(d.found && !d.cur[0], "a key right after another: no description");
        DESC("Fixes", "LongText"); sm_desc_text(d.cur, "LongText", 0, 0, out, sizeof out);
        CHECK(!strcmp(out, "Long text drawn whole."), "a comment after a blank line starts a new block: [%s]", out);
        DESC("Interface", "Size");
        CHECK(!d.found, "a key of another section is not taken");
        DESC("Fixes", "Missing");
        CHECK(!d.found, "missing key: not found (nothing shown)");
    }
    /* word wrap with "..." */
    {
        int st[3], le[3], dots, n;
        n = sm_wrap("aaa bbb ccc", 110, tw_sub, 0, 3, st, le, &dots);
        CHECK(n == 1 && le[0] == 11 && !dots, "fits on one line");
        n = sm_wrap("aaa bbb ccc ddd", 70, tw_sub, 0, 3, st, le, &dots);
        CHECK(n == 2 && le[0] == 7 && st[1] == 8 && le[1] == 7 && !dots, "two lines at a space (%d: %d, %d %d)", n, le[0], st[1], le[1]);
        n = sm_wrap("aaa bbb ccc ddd eee fff ggg", 70, tw_sub, 0, 2, st, le, &dots);
        CHECK(n == 2 && dots && le[1] == 3, "too long: the last line shortened for \"...\" (%d, %d)", n, le[1]);
        n = sm_wrap("aaaaaaaaaaaaaaaa bb", 70, tw_sub, 0, 3, st, le, &dots);
        CHECK(n == 2 && le[0] == 16, "a word longer than the line stays whole");
    }
    /* Up / Down skip headings and wrap */
    {
        static const char k[6] = { 'h', 'w', 'c', 'h', 's', 'w' };
        static const char hh[2] = { 'h', 'h' };
        CHECK(sm_next_sel(k, 6, 1, 1) == 2 && sm_next_sel(k, 6, 2, 1) == 4, "down skips a heading");
        CHECK(sm_next_sel(k, 6, 4, -1) == 2 && sm_next_sel(k, 6, 1, -1) == 5, "up skips headings and wraps");
        CHECK(sm_next_sel(k, 6, 5, 1) == 1 && sm_next_sel(k, 6, 0, 1) == 1, "down wraps past the first heading");
        CHECK(sm_next_sel(hh, 2, 0, 1) == 0, "headings only: stays");
    }
    /* every row of every page has a description in the shipped ini (argv[1]; the replay passes it) */
    if (argc > 1) {
        static char file[65536]; FILE* f = fopen(argv[1], "rb"); int len = f ? (int)fread(file, 1, sizeof file - 1, f) : 0, i, j, a, b;
        if (f) fclose(f);
        CHECK(len > 1000, "shipped ini read (%s)", argv[1]);
        for (i = 0; i < SM_NPAGES; i++) for (j = 0; sm_pages[i].rows && j < sm_pages[i].n; j++) {
            const SmRowDef* r = &sm_pages[i].rows[j]; static SmDesc d; char out[600];
            if (r->kind == 'h' || r->kind == 'a') continue;
            CHECK(r->file == 0 || r->file == SM_DXW, "[%s] %s: file", r->section, r->key);
            CHECK(!r->file == !r->desc, "[%s] %s: a DXWrapper row brings its own description, ours read the ini", r->section, r->key);
            if (r->desc) {           /* M2d D2: DXWrapper's rows (its file has no comments) */
                int k; for (k = 0; r->desc[k] && k < SM_DESCN - 1; k++) d.cur[k] = r->desc[k]; d.cur[k] = 0; d.found = 1;
                CHECK(!r->desc[k] && k < 400, "[%s] %s: description short enough for the info area (%d)", r->section, r->key, k);
            } else {
                sm_desc_begin(&d, r->section, r->key);
                for (a = 0; a < len; a = b + 1) { for (b = a; b < len && file[b] != '\n'; b++) ; sm_desc_line(&d, file + a, b - a); }
            }
            sm_desc_text(d.cur, r->key, 0, 0, out, sizeof out);
            CHECK(d.found && strlen(out) > 15, "[%s] %s: a description in the shipped ini (%s)", r->section, r->key, out);
            CHECK(!r->desc || strncmp(out, r->key, strlen(r->key)), "[%s] %s: the leading \"Key:\" left out (%s)", r->section, r->key, out);
            if (r->kind == 'c') {        /* C5: every option of a choice shows a description (its own line, or the setting's) */
                char v[24], sh[40]; int o;
                for (o = 0; sm_opt(r->opts, o, v, sizeof v, sh, sizeof sh); o++) {
                    sm_desc_text(d.cur, r->key, v, sh, out, sizeof out);
                    CHECK(strlen(out) > 15, "[%s] %s=%s: a description for the option (%s)", r->section, r->key, v, out);
                }
                CHECK(o >= 2 && o - 1 >= r->def, "[%s] %s: %d options, default %d", r->section, r->key, o, r->def);
            }
        }
    }
    /* C5: the panel at common screen sizes: inside the screen and inside a 4:3 area (pillarboxed menus),
       centred on whole pixels, 1:1 at 2160 lines; the smallest text (the 28 px tags and prompts) at
       least 12 px at 1080p */
    {
        static const int sz[6][2] = { { 3840, 2160 }, { 2560, 1440 }, { 1920, 1080 }, { 1920, 1200 }, { 1680, 1050 }, { 1024, 768 } };
        int k; float s, x0, y0;
        for (k = 0; k < 6; k++) {
            int W = sz[k][0], H = sz[k][1];
            sm_place(W, H, &s, &x0, &y0);
            CHECK(x0 >= 0 && y0 >= 0 && x0 + SM_PW * s <= W && y0 + SM_H * s <= H, "%dx%d: panel inside the screen (%g,%g)", W, H, x0, y0);
            CHECK(SM_PW * s <= H * 4.0f / 3.0f, "%dx%d: panel inside the 4:3 area", W, H);
            CHECK(x0 == (float)(int)x0 && y0 == (float)(int)y0, "%dx%d: corner on whole pixels", W, H);
            CHECK(x0 - ((W - SM_PW * s) * 0.5f) > -1.0f && x0 - ((W - SM_PW * s) * 0.5f) <= 0.0f, "%dx%d: centred", W, H);
        }
        sm_place(3840, 2160, &s, &x0, &y0);
        CHECK(s == 1.0f && x0 == 1140 && y0 == 130, "4K: 1:1, corner 1140,130 (%g, %g,%g)", s, x0, y0);
        sm_place(1920, 1080, &s, &x0, &y0);
        CHECK(s == 0.5f && x0 == 570 && y0 == 65, "1080p: half size, corner 570,65 (%g, %g,%g)", s, x0, y0);
        CHECK(28 * s >= 12, "1080p: the smallest text %g px", 28 * s);
    }
    if (fails) { printf("%d failure(s)\n", fails); return 1; }
    printf("SETTINGS MENU PASSED\n");
    return 0;
}
