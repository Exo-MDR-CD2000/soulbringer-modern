/* Offline test of the plain-C part of src/brightness.inc: the keys' steps and repeat, the fade, the level's
   text, the band's quads (design L: no moon or sun, the level at the title's size). Run: cc -O1 -o test_brightness tests/eax/test_brightness.c -Isrc
   Prints BRIGHTNESS PASSED (exit 0) or the failures. */
#include <stdio.h>
#include <string.h>
typedef unsigned int DWORD;
#define EN_TEST
#include "eax_notice.inc"
#define __thiscall
#define BR_TEST
#include "brightness.inc"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static float minx(const float* v, int n) { float m = 1e9f; int k; for (k = 0; k < n * 6; k++) if (v[k * 8] < m) m = v[k * 8]; return m; }
static float maxx(const float* v, int n) { float m = -1e9f; int k; for (k = 0; k < n * 6; k++) if (v[k * 8] > m) m = v[k * 8]; return m; }

int main(void) {
    DWORD k[2] = { 0, 0 }, t;
    int v, i, fires, n;
    char s[8];
    static float q[48 * BR_MAXQ];
    EnStrip title = { 512, 0, 300, 85 };
    BrDigs dg;
    /* steps of 5 %, kept to 10-300 */
    CHECK(br_step(100, 1) == 105 && br_step(100, -1) == 95, "5 %% a step");
    CHECK(br_step(10, -1) == 10 && br_step(300, 1) == 300 && br_step(12, -1) == 10, "10-300 %%");
    for (v = 100, i = 0; i < 100; i++) v = br_step(v, -1);
    CHECK(v == 10, "never below 10 %% (the game's own reached a black screen)");
    /* a press fires at once; held: again after 0.4 s, then every 80 ms */
    CHECK(br_key(k, 1, 1000) == 1, "pressed: at once");
    CHECK(br_key(k, 1, 1100) == 0 && br_key(k, 1, 1399) == 0, "no repeat before 0.4 s");
    CHECK(br_key(k, 1, 1400) == 1, "the first repeat at 0.4 s");
    CHECK(br_key(k, 1, 1479) == 0 && br_key(k, 1, 1480) == 1, "then every 80 ms");
    CHECK(br_key(k, 0, 1500) == 0 && br_key(k, 1, 1510) == 1, "let go and pressed again: at once");
    for (fires = 0, k[0] = 0, t = 0; t <= 4000; t += 10) fires += br_key(k, 1, 5000 + t);
    CHECK(fires >= 45 && fires <= 47, "held 4 s: %d steps (one, then 1/80 ms after 0.4 s)", fires);
    for (v = 10, k[0] = 0, t = 0; v < 300; t += 10) if (br_key(k, 1, 9000 + t)) v = br_step(v, 1);
    CHECK(t > 4000 && t < 5000, "10 -> 300 %% held: %u ms (about 4.6 s)", t);
    /* the band after the last press: 1.5 s, then 0.4 s fading */
    CHECK(br_alpha(0) == 255 && br_alpha(1500) == 255 && br_alpha(1700) > 100 && br_alpha(1700) < 155 && br_alpha(1900) == 0, "fade");
    /* the level's text */
    br_text(120, s); CHECK(!strcmp(s, "120 %"), "%s", s);
    br_text(10, s);  CHECK(!strcmp(s, "10 %"), "%s", s);
    br_text(300, s); CHECK(!strcmp(s, "300 %"), "%s", s);
    /* the band: a digits strip of 16-texel digits, 8-texel space and 20-texel percent */
    memset(&dg, 0, sizeof dg);
    dg.st.x = 820; dg.st.y = 0; dg.st.w = 260; dg.st.h = 45; dg.d = 2;
    for (i = 0; i < BR_ND; i++) { dg.a[i] = (short)(i < 10 ? 16 : i == 10 ? 8 : 20); dg.x[i] = (short)(1 + i * 22); }
    CHECK(br_numw_max(&dg) == 3 * 16 + 8 + 20 + 4, "the tag fits the widest level");
    n = br_banner(3840, 2160, &title, &dg, 120, 1, 255, q, 1024);
    CHECK(n == 9 + 1 + 6 + 4, "quads %d (band 9, title 1, slider 6, \"120 %%\" 4)", n);
    {
        float bw = 2 * BR_M + 300 + BR_GAP + BR_SLW + BR_GAP + br_numw_max(&dg);
        CHECK(minx(q, n) == (float)(int)((3840 - bw) * 0.5f + 0.5f) && maxx(q, n) <= (3840 + bw) * 0.5f + 1, "centred, as wide as its content: %.1f-%.1f (band %.0f)", minx(q, n), maxx(q, n), bw);
        CHECK(q[1] == 108.0f && q[48 + 1] == 108.0f, "at the top, at 5 %% as the EAX notice: %.1f", q[1]);
        /* the letters start just inside the soft end: BR_M = EN_RAMP + 24 */
        CHECK(q[9 * 48] - minx(q, n) == BR_M, "title %.1f from the band's end", q[9 * 48] - minx(q, n));
    }
    {   /* the band never moves with the level; the knob does, the 100 % mark stays */
        static float q2[48 * BR_MAXQ];
        int n2 = br_banner(3840, 2160, &title, &dg, 10, 1, 255, q2, 1024), n3;
        float x120 = q[10 * 48 + 8], x10 = q2[10 * 48 + 8];   /* the lit rail's right end = the knob's left edge */
        CHECK(minx(q2, n2) == minx(q, n) && maxx(q2, n2) == maxx(q, n), "the band's ends at 10 %% and 120 %% alike");
        CHECK(x10 < x120, "the knob moves left at 10 %%: %.1f < %.1f", x10, x120);
        CHECK(br_knob(10, 0, 620, 29.9f, 29.9f) == 29.9f && br_knob(300, 0, 620, 29.9f, 29.9f) > 620 - 2 * 29.9f - 0.01f, "the knob's ends");
        n3 = br_banner(1920, 1080, &title, &dg, 120, 1, 255, q2, 1024);
        CHECK(n3 == n && maxx(q2, n3) - minx(q2, n3) < (maxx(q, n) - minx(q, n)) * 0.5f + 2, "1080p: half the size");
        /* the level: on the title's line, inside the band, orange */
        CHECK(q[(n - 1) * 48 + 8 + 0] <= maxx(q, n) - BR_M + 1 && ((DWORD*)q)[(n - 1) * 48 + 4] == en_vc(255, 0xD2783Cu, 255), "the level's last glyph inside the right margin, orange");
        n3 = br_banner(3840, 2160, &title, &dg, 120, 0, 255, q2, 1024);
        CHECK(n3 == n - 3, "no game page: a plain line and a plain knob (%d quads)", n3);
    }
    if (fails) { printf("%d failure(s)\n", fails); return 1; }
    printf("BRIGHTNESS PASSED\n");
    return 0;
}
