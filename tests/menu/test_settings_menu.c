/* tests/menu/test_settings_menu.c - plain-C part of src/settings_menu.inc (sm_*): the size a row
   shows, steps, depth in the tree, held-key repeat. Run by tests/replay/replay.py. */
#include <stdio.h>
#include <string.h>
typedef unsigned long DWORD;
#define SM_TEST
#include "settings_menu.inc"

static int fails;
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
    CHECK(sm_step(0, 150, 10) == 160, "from follows: starts at the size it follows");
    CHECK(sm_step(120, 150, -10) == 110, "own size stepped");
    CHECK(sm_step(55, 100, -10) == SM_MIN && sm_step(595, 100, 10) == SM_MAX, "steps clamped");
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
        CHECK(sm_knob_x(SM_MIN, 0, 500, 30, 30) == 30 && sm_knob_x(SM_MAX, 0, 500, 30, 30) == 440, "knob at the ends for 50 and 600");
    }
    if (fails) { printf("%d failure(s)\n", fails); return 1; }
    printf("SETTINGS MENU PASSED\n");
    return 0;
}
