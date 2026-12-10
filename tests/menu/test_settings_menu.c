/* tests/menu/test_settings_menu.c - plain-C part of src/settings_menu.inc (sm_*): the size a row
   shows, steps, depth in the tree, held-key repeat. Run by tests/replay/replay.py. */
#include <stdio.h>
#include <string.h>
typedef unsigned long DWORD;
#define SM_TEST
#include "settings_menu.inc"

static int fails;
static float tw_linear(int em, void* c) { (void)c; return em * 10.0f; }   /* a label 10 em wide */
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void) {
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
        char b[32]; int p[3] = { 0, SM_TXT_Y, 0 }, x, y, n;
        sm_pretty("MainMenu", b, sizeof b); CHECK(!strcmp(b, "Main menu"), "label %s", b);
        sm_pretty("HudLabels", b, sizeof b); CHECK(!strcmp(b, "HUD labels"), "label %s", b);
        sm_pretty("CombatNumbers", b, sizeof b); CHECK(!strcmp(b, "Combat numbers"), "label %s", b);
        sm_pretty("Size", b, sizeof b); CHECK(!strcmp(b, "Size"), "label %s", b);
        CHECK(sm_pack(p, 600, 60, &x, &y) && x == 0 && y == SM_TXT_Y, "first strip at the atlas's text rows");
        CHECK(sm_pack(p, 400, 40, &x, &y) && x == 602 && y == SM_TXT_Y, "next one beside it");
        CHECK(sm_pack(p, 100, 40, &x, &y) && x == 0 && y == SM_TXT_Y + 62, "a new shelf under the tallest");
        CHECK(!sm_pack(p, SM_SIDE + 1, 10, &x, &y), "wider than the texture: no");
        for (n = 0; sm_pack(p, 1000, 100, &x, &y); n++) ;
        CHECK(n > 0 && n < 9, "stops at the texture's bottom (%d shelves)", n);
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
                CHECK(r->kind == 'h' || r->kind == 's' || r->kind == 'w' || r->kind == 'c', "row %d of %s: kind", j, sm_pages[i].name);
                CHECK(r->label && r->label[0], "row %d of %s: label", j, sm_pages[i].name);
                if (r->kind == 'h') { CHECK(!r->key && j + 1 < sm_pages[i].n && sm_pages[i].rows[j + 1].kind != 'h', "heading %s: no key, a row under it", r->label); continue; }
                CHECK(r->section && r->key, "row %s: section and key", r->label);
                if (r->kind == 's') {
                    CHECK(r->lo < r->hi && r->def >= r->lo && r->def <= r->hi && r->step > 0, "row %s range", r->key);
                    CHECK(r->unit == '%' || r->unit == 'p' || r->unit == 's', "row %s unit", r->key);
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
    /* Up / Down skip headings and wrap */
    {
        static const char k[6] = { 'h', 'w', 'c', 'h', 's', 'w' };
        static const char hh[2] = { 'h', 'h' };
        CHECK(sm_next_sel(k, 6, 1, 1) == 2 && sm_next_sel(k, 6, 2, 1) == 4, "down skips a heading");
        CHECK(sm_next_sel(k, 6, 4, -1) == 2 && sm_next_sel(k, 6, 1, -1) == 5, "up skips headings and wraps");
        CHECK(sm_next_sel(k, 6, 5, 1) == 1 && sm_next_sel(k, 6, 0, 1) == 1, "down wraps past the first heading");
        CHECK(sm_next_sel(hh, 2, 0, 1) == 0, "headings only: stays");
    }
    if (fails) { printf("%d failure(s)\n", fails); return 1; }
    printf("SETTINGS MENU PASSED\n");
    return 0;
}
