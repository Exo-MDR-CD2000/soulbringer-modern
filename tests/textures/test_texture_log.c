/* Offline test of the plain-C part of src/texture_log.inc (HD textures phase 0): the FNV-1a 64
   hash (the pack's file names), names, bytes per pixel, the pack index, the table of textures
   seen, draw classes, the memory sums, which slots are followed.
   Run: cc -O1 -o test_texture_log tests/textures/test_texture_log.c -Isrc
   Prints TEXTURE LOG PASSED (exit 0) or the failures; also "HASH64K <hex>" for replay.py to
   compare with Python's hash of the same buffer. */
#include <stdio.h>
#include <string.h>
#define TL_TEST
#include "texture_log.inc"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)
static unsigned char buf[65536];

int main(void) {
    char hex[17]; tl_u64 h; int i, isNew, a, b;
    /* FNV-1a 64: the published test vectors */
    CHECK(tl_fnv64((const unsigned char*)"", 0) == 0xcbf29ce484222325ull, "empty");
    CHECK(tl_fnv64((const unsigned char*)"a", 1) == 0xaf63dc4c8601ec8cull, "\"a\"");
    CHECK(tl_fnv64((const unsigned char*)"foobar", 6) == 0x85944171f73967e8ull, "\"foobar\"");
    for (i = 0; i < 65536; i++) buf[i] = (unsigned char)(i * 31 + 7);
    tl_hex(tl_fnv64(buf, sizeof buf), hex);
    printf("HASH64K %s\n", hex);
    /* names: 16 hex digits + .raw, any case; lower case out */
    tl_hex(0x00b6b84ef25fc6c3ull, hex);
    CHECK(!strcmp(hex, "00b6b84ef25fc6c3"), "hex with a leading zero: %s", hex);
    CHECK(tl_parse_name("00b6b84ef25fc6c3.raw", &h) && h == 0x00b6b84ef25fc6c3ull, "parse");
    CHECK(tl_parse_name("00B6B84EF25FC6C3.RAW", &h) && h == 0x00b6b84ef25fc6c3ull, "parse upper case");
    CHECK(!tl_parse_name("00b6b84ef25fc6c.raw", &h), "15 digits");
    CHECK(!tl_parse_name("00b6b84ef25fc6c33.raw", &h), "17 digits");
    CHECK(!tl_parse_name("00b6b84ef25fc6cg.raw", &h), "not hex");
    CHECK(!tl_parse_name("00b6b84ef25fc6c3.png", &h), "other extension");
    CHECK(!tl_parse_name("00b6b84ef25fc6c3.raw.bak", &h), "trailing text");
    /* bytes per pixel by format code (the renderer's table) */
    CHECK(tl_bpp(1) == 1 && tl_bpp(4) == 2 && tl_bpp(2) == 2 && tl_bpp(0x80) == 4 && tl_bpp(0x40) == 4 && tl_bpp(0) == 0, "bpp");
    /* the pack index: sorted, found, the folders of a hash in both */
    tl_pack_add(500, 2); tl_pack_add(7, 1); tl_pack_add(0xffffffffffffffffull, 1); tl_pack_add(500, 1); tl_pack_add(42, 2);
    tl_pack_sort();
    for (i = 1; i < g_tlPackN; i++) CHECK(g_tlPack[i - 1] <= g_tlPack[i], "sorted at %d", i);
    CHECK(tl_pack_find(7) == 1 && tl_pack_find(42) == 2 && tl_pack_find(500) == 3 && tl_pack_find(0xffffffffffffffffull) == 1, "found");
    CHECK(tl_pack_find(8) == 0 && tl_pack_find(0) == 0 && tl_pack_find(501) == 0, "not found");
    /* a bigger index, out of order */
    g_tlPackN = 0;
    for (i = 0; i < 3220; i++) tl_pack_add(((tl_u64)(i * 2654435761u) << 20) ^ (tl_u64)i, (i & 1) + 1);
    tl_pack_sort();
    for (i = 1; i < g_tlPackN; i++) if (g_tlPack[i - 1] > g_tlPack[i]) { CHECK(0, "3220 names not sorted at %d", i); break; }
    for (i = 0, a = 0; i < 3220; i++) a += tl_pack_find(((tl_u64)(i * 2654435761u) << 20) ^ (tl_u64)i) == (i & 1) + 1;
    CHECK(a == 3220, "3220 names found with their folder (%d)", a);
    /* textures seen: new once, then the same index */
    a = tl_seen(12345, &isNew); CHECK(a >= 0 && isNew, "new");
    g_tlSeen[a].uploads = 1;
    b = tl_seen(12345, &isNew); CHECK(b == a && !isNew, "seen again");
    /* the table stops at 7/8 full instead of looping forever */
    for (i = 0, a = 0; i < TL_SEEN; i++) { int k = tl_seen(1000000 + (tl_u64)i * 7919, &isNew); if (k < 0) break; g_tlSeen[k].uploads = 1; a++; }
    CHECK(g_tlSeenFull && a < TL_SEEN && g_tlSeenN == TL_SEEN * 7 / 8, "full at 7/8 (%d added, %d in all)", a, g_tlSeenN);
    CHECK(tl_seen(12345, &isNew) >= 0 && !isNew, "an old hash is still found when full");
    /* draw classes from rhw */
    CHECK(tl_rhw_class(1.0f) == 1 && tl_rhw_class(0.333f) == 2 && tl_rhw_class(0.002f) == 4 && tl_rhw_class(0.0f) == 4, "classes");
    CHECK(!strcmp(tl_class_name(5), "flat+world") && !strcmp(tl_class_name(0), "unseen"), "class names");
    /* memory sums */
    {
        TlMem m; memset(&m, 0, sizeof m);
        tl_mem_add(&m, 0x10000, 0, 100 << 20); tl_mem_add(&m, 0x10000, 0, 300 << 20);
        tl_mem_add(&m, 0x1000, 0x20000, 50 << 20); tl_mem_add(&m, 0x1000, 0x1000000, 20 << 20); tl_mem_add(&m, 0x1000, 0x40000, 5 << 20);
        tl_mem_add(&m, 0x2000, 0x20000, 64 << 20);
        CHECK(m.freeT == 400u << 20 && m.freeMax == 300u << 20, "free %u largest %u", m.freeT >> 20, m.freeMax >> 20);
        CHECK(m.commit == 75u << 20 && m.priv == 50u << 20 && m.image == 20u << 20 && m.mapped == 5u << 20 && m.reserve == 64u << 20, "committed / reserved");
    }
    /* followed slots: ordinary 8/16-bit textures up to 256; never the font pages or 0xF0 */
    CHECK(tl_candidate(3, 256, 256, 4) && tl_candidate(3, 64, 64, 1), "ordinary slots");
    CHECK(!tl_candidate(0x4E, 256, 256, 1) && !tl_candidate(0x51, 256, 256, 1) && !tl_candidate(0xF0, 1024, 1024, 0x80), "font pages and the EAX slot never");
    CHECK(!tl_candidate(3, 512, 256, 4) && !tl_candidate(3, 256, 256, 0x80) && !tl_candidate(3, 0, 256, 4), "too large, other formats, empty");
    if (fails) { printf("TEXTURE LOG FAILED (%d)\n", fails); return 1; }
    printf("TEXTURE LOG PASSED\n");
    return 0;
}
