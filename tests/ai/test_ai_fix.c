/* Offline test of src/ai_fix.inc ([Fixes] PathfindingFix), plain-C part: recognising GOG's six
 * hooks in ai.dll, ai.dll's own bytes and anything else. With SBM_GAME_DIR set, the bytes it puts
 * back are also checked against the game's data\ai.dll. Prints "AI FIX PASSED". */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define AF_TEST
#include "ai_fix.inc"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

/* a fake ai.dll image: original bytes at every site, optionally GOG's jumps */
static unsigned char img[0x40000];
static const unsigned AI = 0x10000000, PD = 0x02A10000;

static void fill_orig(void) {
    int i;
    memset(img, 0x90, sizeof img);
    for (i = AF_SITES - 1; i >= 0; i--) memcpy(img + af_rva[i], af_orig[i], 5 + af_tail[i]);
    /* the first site's tail is the second site's first byte: write the second site last */
    memcpy(img + af_rva[1], af_orig[1], 5 + af_tail[1]);
}
static void hook(int i, unsigned target) {
    unsigned rel = target - (AI + af_rva[i] + 5);
    unsigned char* p = img + af_rva[i];
    p[0] = 0xE9; p[1] = rel; p[2] = rel >> 8; p[3] = rel >> 16; p[4] = rel >> 24;
}
static int plan(int st[AF_SITES]) {
    const unsigned char* mem[AF_SITES]; int i;
    for (i = 0; i < AF_SITES; i++) mem[i] = img + af_rva[i];
    return af_plan(mem, AI, PD, st);
}

int main(void) {
    int st[AF_SITES], i, ok;
    const char* gd;

    /* sites must not overlap except the documented first/second pair */
    for (i = 0; i + 1 < AF_SITES; i++) if (i != 0) CHECK(af_rva[i] + 5 + af_tail[i] <= af_rva[i + 1] || af_rva[i + 1] < af_rva[i], "site %d overlaps the next", i);
    CHECK(af_rva[0] + 5 + af_tail[0] <= af_rva[1] + 1 && af_rva[0] + 5 == af_rva[1] - 1, "first site's tail should be the byte before the second site");

    /* untouched ai.dll: all original */
    fill_orig();
    ok = plan(st);
    CHECK(ok, "original image not accepted");
    for (i = 0; i < AF_SITES; i++) CHECK(st[i] == 0, "site %d: original read as %d", i, st[i]);

    /* GOG's hooks everywhere (as patch.dll writes them): all hooked */
    fill_orig();
    for (i = 0; i < AF_SITES; i++) hook(i, PD + af_handler[i]);
    ok = plan(st);
    CHECK(ok, "GOG-hooked image not accepted");
    for (i = 0; i < AF_SITES; i++) CHECK(st[i] == 1, "site %d: GOG hook read as %d", i, st[i]);

    /* restoring every hooked site gives the original image back */
    for (i = 0; i < AF_SITES; i++) if (st[i] == 1) memcpy(img + af_rva[i], af_orig[i], 5);
    ok = plan(st);
    CHECK(ok, "restored image not accepted");
    for (i = 0; i < AF_SITES; i++) CHECK(st[i] == 0, "site %d not original after restoring", i);

    /* mixed: some hooked, some original (a partly hooked ai.dll is still handled) */
    fill_orig();
    hook(2, PD + af_handler[2]);
    ok = plan(st);
    CHECK(ok && st[2] == 1 && st[0] == 0, "mixed image");

    /* a jump to the wrong handler: unknown, nothing changed */
    fill_orig();
    for (i = 0; i < AF_SITES; i++) hook(i, PD + af_handler[i]);
    hook(3, PD + af_handler[4]);
    ok = plan(st);
    CHECK(!ok && st[3] == -1, "jump to the wrong handler accepted");

    /* a jump somewhere else (another tool's hook): unknown */
    fill_orig();
    hook(4, 0x00401000);
    ok = plan(st);
    CHECK(!ok && st[4] == -1, "foreign jump accepted");

    /* no patch.dll loaded: a jump cannot be GOG's */
    {
        const unsigned char* mem[AF_SITES];
        fill_orig(); hook(0, PD + af_handler[0]);
        for (i = 0; i < AF_SITES; i++) mem[i] = img + af_rva[i];
        ok = af_plan(mem, AI, 0, st);
        CHECK(!ok && st[0] == -1, "jump accepted without patch.dll");
    }

    /* a different ai.dll (tail bytes differ): unknown */
    fill_orig();
    img[af_rva[5] + 6] ^= 0xFF;
    ok = plan(st);
    CHECK(!ok && st[5] == -1, "different tail accepted");

    /* other bytes in place of the original: unknown */
    fill_orig();
    img[af_rva[3] + 1] ^= 0x01;
    ok = plan(st);
    CHECK(!ok && st[3] == -1, "changed bytes accepted");

    /* against the game's ai.dll (Steam/GOG, SHA-256 39ca26b8...) */
    gd = getenv("SBM_GAME_DIR");
    if (gd) {
        char path[1024]; FILE* f; long n; unsigned char* d;
        snprintf(path, sizeof path, "%s/data/ai.dll", gd);
        f = fopen(path, "rb");
        if (f) {
            unsigned o, ns, so, k, va, rs, rp;
            fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
            d = malloc(n); fread(d, 1, n, f); fclose(f);
            o = *(unsigned*)(d + 0x3C); ns = *(unsigned short*)(d + o + 6); so = *(unsigned short*)(d + o + 20);
            for (i = 0; i < AF_SITES; i++) {
                int found = 0;
                for (k = 0; k < ns; k++) {
                    unsigned char* s = d + o + 24 + so + 40 * k;
                    va = *(unsigned*)(s + 12); rs = *(unsigned*)(s + 16); rp = *(unsigned*)(s + 20);
                    if (af_rva[i] >= va && af_rva[i] < va + rs) {
                        found = 1;
                        CHECK(!memcmp(d + rp + af_rva[i] - va, af_orig[i], 5 + af_tail[i]), "site %d: bytes differ from the game's ai.dll", i);
                    }
                }
                CHECK(found, "site %d not in any section of ai.dll", i);
            }
            free(d);
            printf("checked against ai.dll: %s\n", path);
        } else printf("note: %s not found\n", path);
    }

    if (fails) { printf("AI FIX FAILED (%d)\n", fails); return 1; }
    printf("AI FIX PASSED\n");
    return 0;
}
