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
#include "texture_hd.inc"     /* the HD loader's plain-C part (th_*) */
#include "texture_dxt.inc"    /* the DXT1 encoder (dx_*) */
#include "texture_color.inc"  /* FullColor (fc_clear) */

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)
static unsigned char buf[65536];
static unsigned char up[1024 * 1024 * 2];

/* DXT1: a block encoded and decoded again */
static unsigned chan_err(unsigned a, unsigned b) {
    unsigned k, m = 0;
    for (k = 0; k < 24; k += 8) { int d = (int)((a >> k) & 255) - (int)((b >> k) & 255); if (d < 0) d = -d; if ((unsigned)d > m) m = (unsigned)d; }
    return m;
}
static int dxt_tests(void) {
    int f0 = fails, i, j;
    unsigned px[16], out[16], worst = 0;
    unsigned char blk[8];
    /* A1R5G5B5 -> ARGB */
    CHECK(dx_argb_1555(0xFC00) == 0xFFFF0000u && dx_argb_1555(0x03E0) == 0x0000FF00u && dx_argb_1555(0x801F) == 0xFF0000FFu && dx_argb_1555(0xFFFF) == 0xFFFFFFFFu, "1555 -> 8888");
    /* one colour: decoded exactly as its RGB565, opaque, 4-colour mode (c0 > c1) */
    for (i = 0; i < 16; i++) px[i] = 0xFF4080C0u;
    dx_block(px, blk); dx_decode(blk, out);
    for (i = 0, j = 1; i < 16; i++) if ((out[i] >> 24) != 255 || chan_err(out[i], px[i]) > 8) j = 0;
    CHECK(j && (blk[0] | blk[1] << 8) > (blk[2] | blk[3] << 8), "solid block: opaque, within RGB565 rounding, 4-colour mode");
    for (i = 0; i < 16; i++) px[i] = 0xFF000000u;
    dx_block(px, blk); dx_decode(blk, out);
    for (i = 0, j = 1; i < 16; i++) if (out[i] != 0xFF000000u) j = 0;
    CHECK(j, "solid black stays opaque black (c0 = c1 = 0 would mean 3-colour mode)");
    /* all transparent */
    for (i = 0; i < 16; i++) px[i] = 0;
    dx_block(px, blk); dx_decode(blk, out);
    for (i = 0, j = 1; i < 16; i++) if (out[i] >> 24) j = 0;
    CHECK(j, "transparent block decodes transparent");
    /* mixed: transparent pixels stay transparent, opaque ones opaque and close */
    for (i = 0; i < 16; i++) px[i] = (i & 1) ? 0 : (0xFF000000u | (unsigned)(i * 16) << 16 | 0x8040);
    dx_block(px, blk); dx_decode(blk, out);
    for (i = 0, j = 1; i < 16; i++) { if (((out[i] >> 24) != 0) != ((px[i] >> 24) != 0)) j = 0; if ((px[i] >> 24) && chan_err(out[i], px[i]) > 60) j = 0; }
    CHECK(j, "transparency kept per pixel, opaque colours close (3 colours with transparency)");
    /* two colours: both endpoints exact */
    for (i = 0; i < 16; i++) px[i] = i < 8 ? 0xFFF80000u : 0xFF0000F8u;
    dx_block(px, blk); dx_decode(blk, out);
    for (i = 0, j = 1; i < 16; i++) if (chan_err(out[i], px[i]) > 8) j = 0;     /* 248 is stored as 31 of 31: decodes as 255 */
    CHECK(j, "two-colour block: both colours (within RGB565 rounding)");
    /* gradients: the largest channel error stays small */
    for (j = 0; j < 64; j++) {
        for (i = 0; i < 16; i++) px[i] = 0xFF000000u | (unsigned)(j * 2 + i * 3) << 16 | (unsigned)(j + i * 5) << 8 | (unsigned)(255 - i * 7);   /* no wrap: real gradients */
        dx_block(px, blk); dx_decode(blk, out);
        for (i = 0; i < 16; i++) if (chan_err(out[i], px[i]) > worst) worst = chan_err(out[i], px[i]);
    }
    CHECK(worst <= 48, "gradient blocks: largest channel error %u", worst);
    /* a solid block decodes to its RGB565 exactly, black included; transparent stays transparent */
    {
        static const unsigned cols[5] = { 0xFF4080C0u, 0xFF000000u, 0xFFFFFFFFu, 0xFF080400u, 0 };
        for (j = 0; j < 5; j++) {
            unsigned want = cols[j] >> 24 ? 0xFF000000u | dx_888(dx_565(cols[j])) : 0;
            dx_solid(cols[j], blk); dx_decode(blk, out);
            for (i = 0; i < 16; i++) if (out[i] != want) break;
            CHECK(i == 16, "solid %08X decodes to %08X (got %08X)", cols[j], want, out[i < 16 ? i : 0]);
        }
    }
    /* an original enlarged 4x and compressed: every pixel decodes to its source pixel (RGB565), 16-bit and 8-bit */
    {
        static unsigned short src16[8 * 4];
        static unsigned char src8[8 * 4], pal[768], dx[(32 / 4) * (16 / 4) * 8];
        unsigned dec[16]; int bad = 0, x, y, bx, by;
        for (i = 0; i < 32; i++) src16[i] = (unsigned short)((i & 1 ? 0x8000 : 0) | (i * 977 & 0x7FFF));
        for (i = 0; i < 768; i++) pal[i] = (unsigned char)(i * 37);
        for (i = 0; i < 32; i++) src8[i] = (unsigned char)(i * 7);
        dx_from_small((const unsigned char*)src16, 8, 4, 2, 0, 4, dx);
        for (by = 0; by < 4; by++) for (bx = 0; bx < 8; bx++) {
            unsigned s = dx_argb_1555(src16[by * 8 + bx]);
            unsigned want = s >> 24 ? 0xFF000000u | dx_888(dx_565(s)) : 0;
            dx_decode(dx + (by * 8 + bx) * 8, dec);
            for (i = 0; i < 16; i++) if (dec[i] != want) bad++;
        }
        CHECK(!bad, "16-bit original 4x: %d pixels wrong", bad);
        dx_from_small(src8, 8, 4, 1, pal, 4, dx); bad = 0;
        for (by = 0; by < 4; by++) for (bx = 0; bx < 8; bx++) {
            unsigned s = dx_argb_8(src8[by * 8 + bx], pal);
            unsigned want = s >> 24 ? 0xFF000000u | dx_888(dx_565(s)) : 0;
            dx_decode(dx + (by * 8 + bx) * 8, dec);
            for (i = 0; i < 16; i++) if (dec[i] != want) bad++;
        }
        CHECK(!bad && !(dx_argb_8(0, pal) >> 24), "8-bit original 4x through the palette, index 0 transparent: %d pixels wrong", bad);
        /* a whole 16-bit texture: blocks in rows, each pixel close to its source */
        dx_from_1555(src16, 8, 4, dx); bad = 0;
        for (bx = 0; bx < 2; bx++) {
            dx_decode(dx + bx * 8, dec);
            for (y = 0; y < 4; y++) for (x = 0; x < 4; x++) {
                unsigned s = dx_argb_1555(src16[y * 8 + bx * 4 + x]);
                if ((s >> 24) != (dec[y * 4 + x] >> 24)) bad++;
            }
        }
        CHECK(!bad, "whole 16-bit texture: transparency per pixel kept (%d wrong)", bad);
    }
    return fails - f0;
}
static int hd_tests(void) {
    int f0 = fails, i, x, y, ok;
    tl_u64 h;
    /* nearest 4x: every output pixel is its source pixel, 8-bit and 16-bit, non-square too */
    for (i = 0; i < 256 * 256; i++) buf[i] = (unsigned char)(i * 7 + (i >> 8));
    th_upscale(buf, 256, 256, 1, 4, up);
    for (y = 0, ok = 1; y < 1024 && ok; y++) for (x = 0; x < 1024; x++) if (up[y * 1024 + x] != buf[(y / 4) * 256 + x / 4]) { ok = 0; break; }
    CHECK(ok, "8-bit 4x nearest");
    th_upscale(buf, 128, 256, 2, 4, up);    /* 16-bit 128x256 source: 512x1024 */
    for (y = 0, ok = 1; y < 1024 && ok; y++) for (x = 0; x < 512; x++)
        if (up[(y * 512 + x) * 2] != buf[((y / 4) * 128 + x / 4) * 2] || up[(y * 512 + x) * 2 + 1] != buf[((y / 4) * 128 + x / 4) * 2 + 1]) { ok = 0; break; }
    CHECK(ok, "16-bit 4x nearest, 128x256");
    /* the interface list: comments, blank lines, upper case, a hash followed by a comment, bad lines */
    {
        static const char t[] = "# a comment\n\n41e2cf4324d9487a  # alphblu.bin\r\n060CD5709AC1D791\n  8d83fb2c51dd4979\t# fetlu\n"
                                "# unsure 0000000000000001  x\nnot a hash\n8d83fb2c51dd497  # 15 digits\n8d83fb2c51dd4979x\n";
        g_thListN = 0;
        CHECK(th_list_parse(t, sizeof t - 1) == 3, "3 hashes read (%d)", g_thListN);
        CHECK(th_is_interface(0x41e2cf4324d9487aull) && th_is_interface(0x060cd5709ac1d791ull) && th_is_interface(0x8d83fb2c51dd4979ull), "listed hashes are Interface");
        CHECK(!th_is_interface(1) && !th_is_interface(0x8d83fb2c51dd497ull) && !th_is_interface(0), "others are World");
        CHECK(th_list_line("ffffffffffffffff", &h) && h == 0xffffffffffffffffull, "a line ending at the end");
    }
    /* the portrait list (2026-12-26): its own list, the interface list untouched */
    {
        static const char t[] = "# portraits\nfd0a8bd8f7f1f81e  # ports/abhol.b16\n306c76e350c8af94  # ports/abhol.bin\n";
        int before = g_thListN;
        g_thPortN = 0;
        CHECK(th_port_parse(t, sizeof t - 1) == 2 && g_thPortN == 2, "2 portrait hashes read (%d)", g_thPortN);
        CHECK(th_is_portrait(0xfd0a8bd8f7f1f81eull) && th_is_portrait(0x306c76e350c8af94ull) && !th_is_portrait(0x41e2cf4324d9487aull), "portraits found, others not");
        CHECK(g_thListN == before && th_is_interface(0x41e2cf4324d9487aull) && !th_is_interface(0xfd0a8bd8f7f1f81eull), "the interface list untouched");
    }
    /* the pool: found again, least recently used replaced, never more blocks than given */
    g_thBlkN = 3; g_thClock = 0; memset(g_thBlk, 0, sizeof g_thBlk);
    {
        int a = th_pool_take(10), b, c, d;
        g_thBlk[a].full = 1;
        b = th_pool_take(11); g_thBlk[b].full = 1;
        c = th_pool_take(12); g_thBlk[c].full = 1;
        CHECK(a != b && b != c && a != c, "three different blocks");
        CHECK(th_pool_find(10) == a, "10 found (and now the most recent)");
        d = th_pool_take(13); g_thBlk[d].full = 1;
        CHECK(d == b, "the least recently used (11) replaced (%d, expected %d)", d, b);
        CHECK(th_pool_find(11) < 0 && th_pool_find(10) == a && th_pool_find(13) == d, "11 gone, 10 and 13 there");
        i = th_pool_take(14);      /* taken but the read failed: not full, so not found, and reused first */
        CHECK(th_pool_find(14) < 0 && th_pool_take(15) == i, "a failed read leaves an empty block, taken next");
        for (i = 0, ok = 1; i < 1000; i++) { int k = th_pool_take(100 + (tl_u64)i); if (k < 0 || k >= 3) ok = 0; else g_thBlk[k].full = 1; }
        CHECK(ok, "1000 files through 3 blocks: always one of the 3");
        g_thBlkN = 0;
        CHECK(th_pool_take(1) < 0 && th_pool_find(1) < 0, "no pool: nothing taken");
    }
    /* the budget: free beyond the reserve, 4 MB a slot */
    CHECK(th_budget(1150, 384, 4096) == 191, "1150 MB free, 384 reserve: %d slots", th_budget(1150, 384, 4096));
    CHECK(th_budget(384, 384, 4096) == 0 && th_budget(100, 384, 4096) == 0 && th_budget(1000, 0, 0) == 0, "nothing beyond the reserve");
    /* the disk cache header: 64 bytes, equal only when every input is equal */
    {
        ThDcHead a, b;
        CHECK(sizeof(ThDcHead) == 64, "the header is 64 bytes (%u)", (unsigned)sizeof(ThDcHead));
        th_dc_head(&a, 0x41e2cf4324d9487aull, 1024, 1024, 2, 2097152, 0x01db123456789abcull, 0);
        th_dc_head(&b, 0x41e2cf4324d9487aull, 1024, 1024, 2, 2097152, 0x01db123456789abcull, 0);
        CHECK(th_dc_same(&a, &b) && a.magic == TH_DC_MAGIC && a.version == TH_DC_VERSION, "the same inputs: the same header");
        th_dc_head(&b, 0x41e2cf4324d9487bull, 1024, 1024, 2, 2097152, 0x01db123456789abcull, 0); CHECK(!th_dc_same(&a, &b), "another texture");
        th_dc_head(&b, 0x41e2cf4324d9487aull, 1024, 1024, 2, 2097153, 0x01db123456789abcull, 0); CHECK(!th_dc_same(&a, &b), "the pack file's size changed");
        th_dc_head(&b, 0x41e2cf4324d9487aull, 1024, 1024, 2, 2097152, 0x01db123456789abdull, 0); CHECK(!th_dc_same(&a, &b), "the pack file was rewritten (time)");
        th_dc_head(&b, 0x41e2cf4324d9487aull, 2048, 2048, 2, 2097152, 0x01db123456789abcull, 0); CHECK(!th_dc_same(&a, &b), "another size");
        th_dc_head(&b, 0x41e2cf4324d9487aull, 1024, 1024, 1, 2097152, 0x01db123456789abcull, 0); CHECK(!th_dc_same(&a, &b), "another format");
        th_dc_head(&b, 0x41e2cf4324d9487aull, 1024, 1024, 2, 2097152, 0x01db123456789abcull, 7); CHECK(!th_dc_same(&a, &b), "another palette");
        b = a; b.version++; CHECK(!th_dc_same(&a, &b), "another encoder version");
    }
    /* larger packs (L1/L2): the slots' scale, MaxSize, a file's scale */
    CHECK(th_slot_scale(1024, 2048) == 4 && th_slot_scale(1024, 4096) == 4 && th_slot_scale(0, 2048) == 4, "a 1024 pack: 4x as before");
    CHECK(th_slot_scale(2048, 2048) == 8 && th_slot_scale(4096, 2048) == 8 && th_slot_scale(4096, 1024) == 4 && th_slot_scale(4096, 4096) == 16, "larger packs: up to MaxSize");
    CHECK(th_max_size(2048) == 2048 && th_max_size(1024) == 1024 && th_max_size(4096) == 4096 && th_max_size(512) == 1024 && th_max_size(3000) == 2048 && th_max_size(99999) == 4096, "MaxSize rounded");
    CHECK(th_file_scale(1024, 256, 256) == 4 && th_file_scale(2048, 256, 256) == 8 && th_file_scale(4096, 256, 256) == 16, "file scale");
    CHECK(th_file_scale(0, 256, 256) == 0 && th_file_scale(1024, 128, 128) == 8 && th_file_scale(1024, 256, 128) == 0 && th_file_scale(3000, 256, 256) == 0, "file scale: none, smaller textures, not square");
    {   /* uncompressed 16-bit, 8 x 8 -> 4 x 4 (r = 2): averages, the majority rule for transparency */
        static unsigned char src[8 * 8 * 2], dst[4 * 4 * 2], d8[4 * 4], s8[8 * 8];
        unsigned short* s16 = (unsigned short*)src; unsigned v;
        for (i = 0; i < 64; i++) s16[i] = 0x8000 | (unsigned short)((i % 8 < 4 ? 10 : 20) << 10);   /* red 10 left half, 20 right */
        s16[0] = 0x8000 | (12 << 10);                                       /* square (0,0): red 10, 10, 10, 12 -> 10.5 -> 11 */
        s16[2] = 0; s16[3] = 0; s16[10] = 0;                                /* square (1,0): 3 of 4 transparent */
        s16[4] = 0; s16[5] = 0;                                             /* square (2,0): 2 of 4 transparent -> opaque, red 20 */
        th_resample_raw(src, 2, 8, 8, dst, 4, 4);
        v = dst[0] | dst[1] << 8; CHECK(v == (0x8000u | (11u << 10)), "averaged red (%04X)", v);
        v = dst[2] | dst[3] << 8; CHECK(v == 0, "mostly transparent: transparent (%04X)", v);
        v = dst[4] | dst[5] << 8; CHECK(v == (0x8000u | (20u << 10)), "half transparent: opaque, the opaque pixels' colour (%04X)", v);
        v = dst[30] | dst[31] << 8; CHECK(v == (0x8000u | (20u << 10)), "plain square kept (%04X)", v);
        for (i = 0; i < 64; i++) s8[i] = (unsigned char)i;
        th_resample_raw(s8, 1, 8, 8, d8, 4, 4);
        CHECK(d8[0] == 9 && d8[1] == 11 && d8[5] == 27, "8-bit: the middle pixel of each square (%u %u %u)", d8[0], d8[1], d8[5]);
        th_resample_raw(d8, 1, 4, 4, s8, 8, 8);
        CHECK(s8[0] == 9 && s8[1] == 9 && s8[2] == 11 && s8[9] == 9 && s8[63] == d8[15], "smaller file: nearest");
    }
    {   /* compressed: a 16 x 16 file into a 4 x 4 slot (r = 4), through the palette for 8-bit */
        static unsigned char s8[16 * 16], pal[768], blk[8];
        unsigned px[16];
        for (i = 0; i < 256; i++) s8[i] = (unsigned char)((i % 16) < 8 ? 1 : 2);   /* left half colour 1, right half colour 2 */
        for (i = 0; i < 16; i++) s8[i * 16] = 0;                           /* 4 of 16 transparent in the left squares: opaque */
        pal[3] = 200; pal[4] = 0; pal[5] = 0; pal[6] = 0; pal[7] = 0; pal[8] = 200;
        dx_from_scaled(s8, 1, pal, 16, 16, 4, 4, blk);
        dx_decode(blk, px);
        CHECK((px[0] >> 24) && ((px[0] >> 16) & 255) > 180 && (px[0] & 255) < 20, "left: opaque red (%08X)", px[0]);
        CHECK((px[3] >> 24) && (px[3] & 255) > 180 && ((px[3] >> 16) & 255) < 20, "right: opaque blue (%08X)", px[3]);
        for (i = 0; i < 256; i++) s8[i] = (unsigned char)(i % 16 < 1 ? 1 : 0);   /* in the left squares 12 of 16 transparent */
        dx_from_scaled(s8, 1, pal, 16, 16, 4, 4, blk);
        dx_decode(blk, px);
        CHECK(!(px[0] >> 24), "mostly transparent: transparent (%08X)", px[0]);
    }
    return fails - f0;
}


int main(void) {
    char hex[17]; tl_u64 h; int i, isNew, a, b;
    /* FNV-1a 64: the published test vectors */
    CHECK(tl_fnv64((const unsigned char*)"", 0) == 0xcbf29ce484222325ull, "empty");
    CHECK(tl_fnv64((const unsigned char*)"a", 1) == 0xaf63dc4c8601ec8cull, "\"a\"");
    CHECK(tl_fnv64((const unsigned char*)"foobar", 6) == 0x85944171f73967e8ull, "\"foobar\"");
    for (i = 0; i < 65536; i++) buf[i] = (unsigned char)(i * 31 + 7);
    tl_hex(tl_fnv64(buf, sizeof buf), hex);
    printf("HASH64K %s\n", hex);
    /* FullColor: only the compression flag goes; the caching bits (0x41, 0x42) and the rest stay */
    {
        unsigned d[16], o[16]; int k;
        for (k = 0; k < 16; k++) d[k] = 0xFFFFFFFFu - (unsigned)k;
        d[5] = 0x42; CHECK(fc_clear(d, o) == 1 && o[5] == 2 && d[5] == 0x42, "FullColor: flag cleared in the copy, %X", o[5]);
        for (k = 0; k < 16; k++) CHECK(k == 5 || o[k] == d[k], "FullColor: dword %d changed", k);
        d[5] = 1; CHECK(fc_clear(d, o) == 0 && o[5] == 1, "FullColor: nothing to clear");
    }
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
    tl_pack_add(500, 2, 1024); tl_pack_add(7, 1, 1024); tl_pack_add(0xffffffffffffffffull, 1, 2048); tl_pack_add(500, 1, 4096); tl_pack_add(42, 2, 1024);
    tl_pack_sort();
    for (i = 1; i < g_tlPackN; i++) CHECK(g_tlPack[i - 1] <= g_tlPack[i], "sorted at %d", i);
    CHECK(tl_pack_find(7) == 1 && tl_pack_find(42) == 2 && tl_pack_find(500) == 3 && tl_pack_find(0xffffffffffffffffull) == 1, "found");
    CHECK(tl_pack_find(8) == 0 && tl_pack_find(0) == 0 && tl_pack_find(501) == 0, "not found");
    /* sides: per folder, the largest kept; a file's side from its size */
    CHECK(tl_pack_side(500, 2) == 1024 && tl_pack_side(500, 1) == 4096 && tl_pack_side(0xffffffffffffffffull, 1) == 2048, "sides per folder");
    CHECK(tl_pack_side(7, 2) == 0 && tl_pack_side(8, 1) == 0, "no side where there is no file");
    CHECK(g_tlPackMaxSide == 4096 && g_tlPackMaxBytes == 4096u * 4096u, "largest side and file (%u, %u)", g_tlPackMaxSide, g_tlPackMaxBytes);
    CHECK(tl_pack_side_of(1024 * 1024, 1) == 1024 && tl_pack_side_of(2048 * 2048 * 2, 2) == 2048 && tl_pack_side_of(4096 * 4096 * 2, 2) == 4096, "sides from sizes");
    CHECK(tl_pack_side_of(1024 * 1024, 2) == 0 && tl_pack_side_of(512 * 512, 1) == 0 && tl_pack_side_of(8192 * 8192, 1) == 0 && tl_pack_side_of(1024 * 1024 + 1, 1) == 0, "other sizes skipped");
    /* a bigger index, out of order */
    g_tlPackN = 0;
    for (i = 0; i < 3220; i++) tl_pack_add(((tl_u64)(i * 2654435761u) << 20) ^ (tl_u64)i, (i & 1) + 1, 1024);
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
    hd_tests();
    dxt_tests();
    if (fails) { printf("TEXTURE LOG FAILED (%d)\n", fails); return 1; }
    printf("TEXTURE LOG PASSED\n");
    return 0;
}
