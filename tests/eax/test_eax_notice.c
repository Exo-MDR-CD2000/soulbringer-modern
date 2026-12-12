/* Offline test of the plain-C part of src/eax_notice.inc: which message, fade, box and text
   pixels, the quad on screen. Run: cc -O1 -o test_eax_notice tests/eax/test_eax_notice.c -Isrc
   Prints EAX NOTICE PASSED (exit 0) or the failures. */
#include <stdio.h>
#include <string.h>
typedef unsigned int DWORD;
#define EN_TEST
#include "eax_notice.inc"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

int main(void) {
    int k;
    /* message per state */
    CHECK(en_state(1, 1) == EN_ON && en_state(1, 0) == EN_ON, "EAX on is on whatever DirectSound");
    CHECK(en_state(0, 1) == EN_OFF_DSOAL && en_state(0, 0) == EN_NO_DSOAL, "off states");
    CHECK(!strcmp(en_text(EN_ON, 2, 1), "EAX 2.0 on (DSOAL)"), "on text: %s", en_text(EN_ON, 2, 1));
    CHECK(!strcmp(en_text(EN_ON, 2, 0), "EAX 2.0 on"), "on text without DSOAL");
    CHECK(!strcmp(en_text(EN_ON, 0, 1), "EAX on (DSOAL)"), "unknown version");
    CHECK(!strcmp(en_text(EN_OFF_DSOAL, 0, 1), "DSOAL found, but EAX is off"), "off with DSOAL");
    CHECK(en_text(EN_NO_DSOAL, 0, 0) == 0, "no DSOAL: no message");
    /* EaxNotice seconds on screen (1-60), fading over the last 0.6 s */
    CHECK(en_show_ms(5) == 5000 && en_show_ms(10) == 10000, "5 and 10 s");
    CHECK(en_show_ms(-3) == 1000 && en_show_ms(1) == 1000 && en_show_ms(500) == 60000, "clamped to 1-60 s");
    CHECK(en_alpha(0, 10000) == 255 && en_alpha(9400, 10000) == 255, "full until 9.4 s");
    CHECK(en_alpha(9700, 10000) > 100 && en_alpha(9700, 10000) < 155, "half way through the fade: %d", en_alpha(9700, 10000));
    CHECK(en_alpha(10000, 10000) == 0 && en_alpha(60000, 10000) == 0, "gone at 10 s");
    for (k = 9400; k < 10000; k += 50) CHECK(en_alpha(k + 50, 10000) <= en_alpha(k, 10000), "fade never brightens at %d", k);
    CHECK(en_alpha(4400, 5000) == 255 && en_alpha(4700, 5000) > 100 && en_alpha(5000, 5000) == 0, "5 s: fades from 4.4 s, gone at 5 s");
    CHECK(en_alpha(0, 1000) == 255 && en_alpha(1000, 1000) == 0, "1 s");
    /* the banner's texts (2026-12-11: the menu's title bar; title and tag centred, no right-hand text) */
    {
        const char *t, *g;
        en_parts(EN_ON, 2, 1, &t, &g);
        CHECK(!strcmp(t, "EAX 2.0 on") && g && !strcmp(g, "DSOAL"), "on with DSOAL: %s / %s", t, g ? g : "-");
        en_parts(EN_ON, 1, 0, &t, &g);
        CHECK(!strcmp(t, "EAX on") && !g, "on without DSOAL: no tag");
        en_parts(EN_OFF_DSOAL, 0, 1, &t, &g);
        CHECK(!strcmp(t, "EAX off") && g, "off with DSOAL: %s", t);
    }
    /* the banner's quads: as wide as title + tag + margins, centred at the top (5 %), 1:1 at 4K, text on whole
       pixels and centred, tag optional, half size at 1080p, the fade in every vertex's alpha, flat UI vertices */
    {
        static float q[48 * EN_MAXQ];
        EnStrip st[2] = { { 16, 0, 330, 85 }, { 350, 0, 100, 44 } };
        float bw = 330 + EN_TAG_GAP + 116 + 2 * EN_MARGIN, l0, r0, r1;
        int n = en_banner(3840, 2160, st, 255, q, 1024), i, j, inside = 1;
        CHECK(n == 15, "quads with a tag: %d", n);
        CHECK(q[0] == (float)(int)((3840 - bw) * 0.5f + 0.5f) && q[1] == 108 && q[8 * 48 + 8] - q[0] == bw && q[17] == 108 + EN_BH, "band %g wide from %g (%g,%g)", bw, q[0], q[8 * 48 + 8], q[17]);
        CHECK((((DWORD*)q)[4] >> 24) == 0 && (((DWORD*)q)[5 * 8 + 4] >> 24) == 0 && (((DWORD*)(q + 48))[4] >> 24) == 0, "soft left end: alpha 0 at the edge");
        CHECK((((DWORD*)(q + 3 * 48))[4] >> 24) == 255, "band middle opaque");
        for (i = 9; i < n; i++) for (j = 0; j < 6; j++) {
            float x = q[i * 48 + j * 8], y = q[i * 48 + j * 8 + 1];
            if (x < q[0] || x > q[8 * 48 + 8] || y < 108 || y > 108 + EN_BH) inside = 0;
            if (j == 0 && (x != (float)(int)x || y != (float)(int)y)) inside = 0;
        }
        CHECK(inside, "text and tag inside the band, on whole pixels");
        l0 = q[9 * 48] - q[0]; r0 = q[10 * 48 + 8]; r1 = q[8 * 48 + 8] - r0;   /* title's left gap; tag border's right edge */
        CHECK(l0 >= EN_MARGIN - 1 && l0 <= EN_MARGIN + 1 && r1 >= EN_MARGIN - 1 && r1 <= EN_MARGIN + 1, "title and tag centred (%g / %g)", l0, r1);
        CHECK(q[9 * 48 + 8] - q[9 * 48] == 330 && q[9 * 48 + 6] > 0.0156f && q[9 * 48 + 6] < 0.0157f, "title 1:1 from its strip");
        st[1].w = 0;
        n = en_banner(3840, 2160, st, 255, q, 1024);
        CHECK(n == 10 && q[8 * 48 + 8] - q[0] == 330 + 2 * EN_MARGIN, "no tag: 10 quads, band hugs the title");
        n = en_banner(1920, 1080, st, 128, q, 1024);
        CHECK(q[8 * 48 + 8] - q[0] == (330 + 2 * EN_MARGIN) / 2 && q[17] - q[1] == EN_BH / 2, "1080p: half size");
        CHECK((((DWORD*)(q + 3 * 48))[4] >> 24) == 128, "fade 128 in the band's alpha");
        CHECK(en_vc(255, 0xFAE8B4u, 255) == 0xFF7D745Au, "vertex colour halved (the renderer doubles it): %08X", en_vc(255, 0xFAE8B4u, 255));
        for (i = 0; i < n; i++) for (k = 0; k < 6; k++) CHECK(q[i * 48 + k * 8 + 3] == 1.0f && q[i * 48 + k * 8 + 2] > 0 && q[i * 48 + k * 8 + 2] < 0.001f, "flat UI vertex %d.%d", i, k);
    }
    if (fails) { printf("EAX NOTICE FAILED (%d)\n", fails); return 1; }
    printf("EAX NOTICE PASSED\n");
    return 0;
}
