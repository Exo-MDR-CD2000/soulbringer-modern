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
static DWORD px[64 * 64];

int main(void) {
    float v[48];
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
    /* box and text pixels */
    memset(px, 0, sizeof px);
    en_box(px, 64, 40, 20);
    CHECK(px[0] == 0xB4000000u && px[19 * 64 + 39] == 0xB4000000u && px[20 * 64] == 0 && px[40] == 0, "box 40x20 only");
    {
        unsigned char cov[4] = { 255, 128, 0, 30 };
        en_blit(px, 64, 2, 2, cov, 2, 2);      /* inside the box */
        CHECK(px[2 * 64 + 2] == 0xFFFFFFFFu, "full coverage: opaque white (%08X)", px[2 * 64 + 2]);
        CHECK((px[2 * 64 + 3] >> 24) == 0xB4, "half coverage under the box alpha keeps the box alpha");
        CHECK(px[3 * 64 + 2] == 0xB4000000u, "no coverage: box unchanged");
        en_blit(px, 64, 50, 50, cov, 2, 2);    /* outside the box: text alone */
        CHECK(px[50 * 64 + 51] == 0x80FFFFFFu, "outside the box: white at the coverage (%08X)", px[50 * 64 + 51]);
        en_blit(px, 64, 63, 63, cov, 2, 2);    /* clipped at the edge, no write outside */
        CHECK(px[63 * 64 + 63] == 0xFFFFFFFFu, "clipped glyph keeps its visible part");
    }
    /* quad: centred at the top, 1:1 at 2160 px, half at 1080, alpha in the vertex colour */
    en_quad(3840, 2160, 400, 96, 1024, 255, v);
    CHECK(v[0] == 1720 && v[8] == 2120 && v[1] == 108 && v[17] == 204, "4K quad (%g,%g)-(%g,%g)", v[0], v[1], v[8], v[17]);
    CHECK(v[6] == 0 && v[14] > 0.39f && v[14] < 0.391f && v[23] > 0.093f && v[23] < 0.094f, "texture part 400x96 of 1024");
    en_quad(1920, 1080, 400, 96, 1024, 128, v);
    CHECK(v[8] - v[0] == 200 && v[17] - v[1] == 48 && (((DWORD*)v)[4] >> 24) == 128, "1080p: half size, alpha 128");
    for (k = 0; k < 6; k++) CHECK(v[k * 8 + 3] == 1.0f && v[k * 8 + 2] > 0 && v[k * 8 + 2] < 0.001f, "flat UI vertex %d (rhw 1, tiny z)", k);
    if (fails) { printf("EAX NOTICE FAILED (%d)\n", fails); return 1; }
    printf("EAX NOTICE PASSED\n");
    return 0;
}
