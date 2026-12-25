/* tests/menu/test_settings_menu.c - plain-C part of src/settings_menu.inc (sm_*): the size a row
   shows, steps, depth in the tree, held-key repeat. Run by tests/replay/replay.py. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
typedef unsigned long DWORD;
#define SM_TEST
#include "settings_menu.inc"

static int fails;
static float tw_linear(int em, void* c) { (void)c; return em * 10.0f; }   /* a label 10 em wide */
static float tw_sub(const char* s, int n, void* c) { (void)s; (void)c; return n * 10.0f; }   /* 10 px a letter */
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void tp_fill(int* val, int p) { int i; for (i = 0; i < TP_SIZES; i++) val[i] = tp_size(p, i, 0); }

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
    /* C3 layout: 88 % of 2160, 18 rows in view (a longer page scrolls, the scroll bar since 2026-12-16: tested below up to SM_ROWS), the info
       area under the rows, prompts above the bottom rail */
    {
        int i;
        CHECK(SM_H == 1900 && SM_VIS == 18, "panel %d high, %d rows in view", SM_H, SM_VIS);
        for (i = 0; i < SM_NPAGES; i++) CHECK(!sm_pages[i].rows || sm_pages[i].n <= SM_ROWS, "page %s within the list's rows (%d of %d; over %d scroll)", sm_pages[i].name, sm_pages[i].n, SM_ROWS, SM_VIS);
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
        CHECK(sm_hit(-5, 500, SM_PW, SM_H, tabs, 2, 0, 0, 0, 5, kind, knob, 0, &idx) == SMH_OUT, "left of the panel: outside");
        CHECK(sm_hit(500, SM_H + 1, SM_PW, SM_H, tabs, 2, 0, 0, 0, 5, kind, knob, 0, &idx) == SMH_OUT, "below: outside");
        CHECK(sm_hit(SM_PW - 128, SM_BY + 42, SM_PW, SM_H, tabs, 2, 0, 0, 0, 5, kind, knob, 0, &idx) == SMH_CLOSE, "the close button");
        h = sm_hit(550, SM_BY + SM_BARH + 40, SM_PW, SM_H, tabs, 2, 1, 1, 0, 5, kind, knob, 0, &idx);
        CHECK(h == SMH_TAB && idx == 2, "the second tab in view, pages from 1 (%d %d)", h, idx);
        CHECK(sm_hit(120, SM_BY + SM_BARH + 40, SM_PW, SM_H, tabs, 2, 1, 1, 0, 5, kind, knob, 0, &idx) == SMH_PREV, "the left prompt when shown");
        CHECK(sm_hit(120, SM_BY + SM_BARH + 40, SM_PW, SM_H, tabs, 2, 0, 0, 0, 5, kind, knob, 0, &idx) == SMH_IN, "... and nothing when not");
        CHECK(sm_hit(300, rowy, SM_PW, SM_H, tabs, 2, 0, 0, 0, 5, kind, knob, 0, &idx) == SMH_IN && idx == 0, "a heading: no row");
        CHECK(sm_hit(knob[1] + 5, rowy + SM_RH, SM_PW, SM_H, tabs, 2, 0, 0, 0, 5, kind, knob, 0, &idx) == SMH_KNOB && idx == 1, "a slider's knob");
        CHECK(sm_hit(knob[1] + 150, rowy + SM_RH, SM_PW, SM_H, tabs, 2, 0, 0, 0, 5, kind, knob, 0, &idx) == SMH_ROW, "the rail away from the knob: only the row (no jump)");
        CHECK(sm_hit(SM_SX0 + 20, rowy + 2 * SM_RH, SM_PW, SM_H, tabs, 2, 0, 0, 0, 5, kind, knob, 0, &idx) == SMH_LEFT && sm_hit(SM_SX1 - 20, rowy + 2 * SM_RH, SM_PW, SM_H, tabs, 2, 0, 0, 0, 5, kind, knob, 0, &idx) == SMH_RIGHT, "a choice's arrows");
        CHECK(sm_hit(SM_SX0 + 50, rowy + 3 * SM_RH, SM_PW, SM_H, tabs, 2, 0, 0, 0, 5, kind, knob, 0, &idx) == SMH_OFF && sm_hit(SM_SX0 + 170, rowy + 3 * SM_RH, SM_PW, SM_H, tabs, 2, 0, 0, 0, 5, kind, knob, 0, &idx) == SMH_ON && idx == 3, "a switch's halves");
        CHECK(sm_hit(300, rowy + 5 * SM_RH, SM_PW, SM_H, tabs, 2, 0, 0, 0, 5, kind, knob, 0, &idx) == SMH_IN, "under the last row: the panel");
    }
    /* the scroll bar (2026-12-16): a page with more rows than the 18 in view */
    {
        char kind[40]; float knob[40], tabs[2] = { 300, 500 }; int i, idx, n, ok = 1, x = SM_SBX + 20, rx = 300;
        for (i = 0; i < 40; i++) { kind[i] = 's'; knob[i] = 900; }
        CHECK(sm_top_max(18) == 0 && sm_top_max(19) == 1 && sm_top_clamp(-3, 30) == 0 && sm_top_clamp(99, 30) == 12, "first row kept in the list");
        CHECK(sm_top_for(0, kind, 19, 17) == 0 && sm_top_for(0, kind, 19, 18) == 1 && sm_top_for(1, kind, 19, 0) == 0 && sm_top_for(5, kind, 30, 10) == 5, "the selected row in view");
        kind[0] = 'h'; CHECK(sm_top_for(3, kind, 30, 1) == 0, "... with its heading"); kind[0] = 's';
        for (n = 19; n <= SM_ROWS; n++) for (i = 0; i <= sm_top_max(n); i++) {
            if (sm_sb_row(sm_sb_y(i, n), n) != i) ok = 0;
            if (sm_sb_y(i, n) < SM_TOP || sm_sb_y(i, n) + sm_sb_len(n) > SM_TOP + SM_SBLEN + 0.5f) ok = 0;
        }
        CHECK(ok, "thumb place -> first row -> place, always on the track");
        CHECK(sm_sb_row(-500, 30) == 0 && sm_sb_row(9999, 30) == 12, "dragged past the ends");
#define SB_HIT(X, Y, N, T) sm_hit(X, Y, SM_PW, SM_H, tabs, 1, 0, 0, 0, N, kind, knob, T, &idx)
        CHECK(SB_HIT(x, SM_TOP + 10, 19, 0) == SMH_THUMB && SB_HIT(x, SM_TOP + SM_SBLEN - 5, 19, 0) == SMH_PGDN && SB_HIT(x, SM_TOP + 5, 19, 1) == SMH_PGUP, "thumb and track");
        CHECK(SB_HIT(x, SM_TOP + 10, 18, 0) == SMH_ROW, "no bar on a page that fits");
        CHECK(SB_HIT(rx, SM_TOP + 10, 19, 1) == SMH_ROW && idx == 1 && SB_HIT(rx, SM_TOP + 17 * SM_RH + 10, 19, 1) == SMH_ROW && idx == 18, "rows under the pointer after scrolling (%d)", idx);
        CHECK(SM_SBX + SM_SBW <= SM_PW - 80 && SM_SBX >= SM_SBLANE && SM_SBLANE >= SM_PW - 110 - SM_SBIN, "the bar between the numbers and the frame");
        CHECK(SM_PW - 110 - SM_SBIN <= SM_SBX - 50, "numbers clear of the bar");
        {   int val[ST_NTEXT] = { 0 }; signed char par[ST_NTEXT];
            for (i = 0; i < ST_NTEXT; i++) par[i] = st_text[i].parent;
            CHECK(!strcmp(st_text[ST_JTITLES].key, "JournalTitles") && sm_eff(val, par, ST_JTITLES) == 150 && sm_eff(val, par, 8) == 100, "journal titles 1.5 times the text");
            val[8] = 300; CHECK(sm_eff(val, par, ST_JTITLES) == 450, "... of Journal's own size");
            val[8] = 500; CHECK(sm_eff(val, par, ST_JTITLES) == SM_MAX, "... at most 600");
            val[ST_JTITLES] = 200; CHECK(sm_eff(val, par, ST_JTITLES) == 200, "... or their own");
        }
        CHECK(SM_SB_X + SM_SB_W < SM_WHITE_X && SM_SB_Y >= SM_ART_Y + SM_SL_H && SM_SB_Y + SM_SB_H <= SM_TXT_Y && SM_SB_X >= SM_QU_W, "its art overlaps no other");
    }
    /* the Text page (2026-12-16): groups at the left, the presets */
    {
        static const char* const first[5] = { "Preset", "Tooltips", "Menus", "Screens", "Game" };
        static const int rows[5] = { 2, 1, 4, 7, 7 };   /* Screens: Spell/Combo since 2026-12-17 */
        int seen[ST_NTEXT + 1] = { 0 }, g, k, i, n, idx, c, lo, hi, val[ST_NTEXT] = { 0 }; signed char par[ST_NTEXT];
        float knob[ST_NTEXT + 1], y;
        CHECK(ST_PRESET < SM_ROWS && ST_NTEXT == TP_SIZES, "room for the sizes and the presets");
        CHECK(sm_tgrps() == 5, "five groups (%d)", sm_tgrps());
        for (g = 0; g < 5; g++) {
            for (k = 0; (i = sm_tgrp_row(g, k, 1)) >= 0; k++) {
                seen[i]++;
                if (!k) CHECK(!strcmp(i == ST_PRESET ? st_preset_row.key : st_text[i].key, first[g]), "group %d's heading", g);
                CHECK(sm_tgrp(i) == g, "row %d in group %d", i, g);
                CHECK(sm_trow_y(g, k) + 44 <= SM_INFO_Y - 20, "group %d row %d over the info area", g, k);
                CHECK(!k || sm_trow_y(g, k) - sm_trow_y(g, k - 1) >= 88, "group %d rows apart", g);
            }
            CHECK(k == rows[g], "group %d: %d rows", g, k);
        }
        for (i = 0, n = 0; i <= ST_NTEXT; i++) n += seen[i] == 1;
        CHECK(n == ST_NTEXT + 1, "every size in one group, once");
        CHECK(sm_tgrp_row(0, 1, 0) < 0 && sm_tgrp_row(0, 1, 1) == 0, "the base size with Custom only");
        for (c = 0; c < 2; c++) {            /* Down goes through all of them and comes round; Up is its way back */
            i = ST_PRESET; n = 0;
            do { k = sm_tnext(i, 1, c); CHECK(sm_tnext(k, -1, c) == i, "up from %d", k); CHECK(c || k, "no base size under a preset"); i = k; n++; } while (i != ST_PRESET && n < 99);
            CHECK(n == ST_NTEXT + c, "down through every row (%d)", n);
        }
        /* the pointer: a group, a button, a row, a knob, the gaps between */
        for (i = 0; i <= ST_NTEXT; i++) knob[i] = 1000;
        CHECK(sm_text_hit(200, SM_GY + 3 * SM_GP + 20, 0, 1, knob, &idx) == SMH_GROUP && idx == 3, "a group");
        CHECK(sm_text_hit(200, SM_GY + SM_GH + 4, 0, 1, knob, &idx) == SMH_IN && sm_text_hit(200, SM_GY + 5 * SM_GP + 20, 0, 1, knob, &idx) == SMH_IN, "between groups and under them");
        for (i = 0; i < TP_N; i++) CHECK(sm_text_hit(SM_TLX + i * SM_CARDP + 5, SM_CARDY + 5, 0, 0, knob, &idx) == SMH_CARD && idx == i, "preset button %d", i);
        CHECK(sm_text_hit(SM_TLX + SM_CARDW + 5, SM_CARDY + 5, 0, 0, knob, &idx) == SMH_IN, "between buttons");
        CHECK(sm_text_hit(SM_TLX + 5, SM_CARDY + 5, 3, 0, knob, &idx) != SMH_CARD, "no buttons in another group");
        CHECK(SM_TLX + (TP_N - 1) * SM_CARDP + SM_CARDW == SM_PW - 110, "the buttons end where the numbers do");
        y = sm_trow_y(3, 2);
        CHECK(sm_text_hit(500, y, 3, 0, knob, &idx) == SMH_ROW && idx == 8 && sm_text_hit(1005, y, 3, 0, knob, &idx) == SMH_KNOB && idx == 8, "Journal: the third row of Screens (%d)", idx);
        y = sm_trow_y(0, 1);
        CHECK(sm_text_hit(500, y, 0, 1, knob, &idx) == SMH_ROW && idx == 0 && sm_text_hit(500, y, 0, 0, knob, &idx) == SMH_IN, "the base size's row");
        CHECK(sm_text_hit(500, SM_INFO_Y + 5, 4, 1, knob, &idx) == SMH_IN, "the info area is none of it");
        /* the presets */
        for (i = 0; i < TP_N; i++) {
            char v[24], d[40];
            CHECK(sm_opt(st_preset_row.opts, i, v, sizeof v, d, sizeof d) && !strcmp(v, tp_name[i]) && tp_find(v) == i, "option %d is %s", i, tp_name[i]);
            { char o[200]; sm_desc_text(st_preset_row.desc, st_preset_row.key, v, d, o, sizeof o); CHECK(!strncmp(o, d, strlen(d)) && strlen(o) > 30 && strlen(o) < 190, "%s: its own description (%s)", v, o); }
        }
        CHECK(sm_opt_count(st_preset_row.opts) == TP_N && st_preset_row.def == TP_CUSTOM, "five, Custom the default");
        CHECK(tp_find(" uhd ") == TP_UHD && tp_find("") == TP_CUSTOM && tp_find("4K") == TP_CUSTOM && tp_find("UHDX") == TP_CUSTOM && tp_find("UH") == TP_CUSTOM, "a preset's name; anything else is Custom");
        for (i = 0; i < ST_NTEXT; i++) par[i] = st_text[i].parent;
#define EFF(p, i) (memset(val, 0, sizeof val), tp_fill(val, p), sm_eff(val, par, i))
        CHECK(EFF(TP_UHD, 1) == 300 && EFF(TP_UHD, 3) == 330 && EFF(TP_UHD, 7) == 270 && EFF(TP_UHD, 8) == 300 && EFF(TP_UHD, ST_JTITLES) == 450 && EFF(TP_UHD, 12) == 270 && EFF(TP_UHD, 18) == 330 && EFF(TP_UHD, 19) == 400, "UHD: the user's sizes at 4K");
        CHECK(!strcmp(st_text[12].key, "SpellCombo") && !strcmp(st_text[12].label, "Spell/Combo") && st_text[12].parent == 6, "Spell/Combo: under Screens, its own label");
        for (i = 0; i < ST_NTEXT; i++) {
            int u = EFF(TP_UHD, i), q = EFF(TP_QHD, i), f = EFF(TP_FHD, i);
            CHECK(abs(q * 3 - u * 2) <= 15 && abs(f * 2 - u) <= 10, "%s: the same share of the screen (%d %d %d)", st_text[i].key, f, q, u);
            CHECK(EFF(TP_ORIGINAL, i) == 100, "%s: the game's size", st_text[i].key);
        }
        CHECK(tp_size(TP_CUSTOM, 3, 170) == 170 && tp_size(TP_UHD, 3, 170) == 330 && tp_size(TP_UHD, 1, 170) == 0, "Custom: the ini's own");
        EFF(TP_UHD, 0);
        sm_trange(val, par, 3, &lo, &hi); CHECK(lo == 270 && hi == 450, "Screens %d - %d", lo, hi);
        sm_trange(val, par, 1, &lo, &hi); CHECK(lo == 300 && hi == 300, "Tooltips %d - %d", lo, hi);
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
