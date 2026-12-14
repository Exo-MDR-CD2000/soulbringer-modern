/* Offline test of src/display/display_core.inc (the display module's plain-C part).
 * Run by tests/replay/replay.py (display_core_test). Prints DISPLAY CORE PASSED. */
#include <stdio.h>
#include <string.h>
#include "display/display_core.inc"

static int fails;
#define CHECK(c, what) do { if (!(c)) { printf("FAIL %s\n", what); fails++; } } while (0)

int main(void) {
    unsigned t;
    /* hot-patch decisions */
    { unsigned char b[10] = { 0xCC,0xCC,0xCC,0xCC,0xCC, 0x8B,0xFF,0x55,0x8B,0xEC };
      CHECK(dc_hotpatch_kind(b, 0x1000, &t) == DC_HP_FRESH && t == 0x1002, "fresh: int3 padding + mov edi,edi"); }
    { unsigned char b[10] = { 0x90,0x90,0x90,0x90,0x90, 0x8B,0xFF,0x56,0x57,0x00 };
      CHECK(dc_hotpatch_kind(b, 0x1000, &t) == DC_HP_FRESH && t == 0x1002, "fresh: nop padding"); }
    { unsigned char b[10] = { 0xC2,0x14,0x00,0xCC,0xCC, 0x8B,0xFF,0x55,0x8B,0xEC };
      CHECK(dc_hotpatch_kind(b, 0x1000, &t) == DC_HP_FRAME && t == 0x1000, "frame prologue without padding: trampoline"); }
    { unsigned char b[10] = { 0xC2,0x14,0x00,0xCC,0xCC, 0x8B,0xFF,0x56,0x8B,0xF1 };
      CHECK(dc_hotpatch_kind(b, 0x1000, &t) == DC_HP_NONE, "mov edi,edi without padding or frame: left alone"); }
    { unsigned char b[10] = { 0xE9,0xFB,0x0F,0x00,0x00, 0xEB,0xF9,0x55,0x8B,0xEC };   /* jmp rel32 at 0xFFB -> 0x1000+0xFFB */
      CHECK(dc_hotpatch_kind(b, 0x1000, &t) == DC_HP_SHORT && t == 0x1FFB, "existing hot-patch: chained to its target"); }
    { unsigned char b[10] = { 0xCC,0xCC,0xCC,0xCC,0xCC, 0xE9,0x00,0x01,0x00,0x00 };
      CHECK(dc_hotpatch_kind(b, 0x1000, &t) == DC_HP_JMP && t == 0x1105, "existing detour jump: chained to its target"); }
    { unsigned char b[10] = { 0xCC,0xCC,0xCC,0xCC,0xCC, 0x55,0x8B,0xEC,0x83,0xEC };
      CHECK(dc_hotpatch_kind(b, 0x1000, &t) == DC_HP_NONE, "plain push ebp: left alone"); }
    { unsigned char b[10] = { 0xCC,0xCC,0xCC,0xCC,0xCC, 0xFF,0x25,0x00,0x10,0x00 };
      CHECK(dc_hotpatch_kind(b, 0x1000, &t) == DC_HP_NONE, "jmp [slot]: decided by the caller"); }

    /* interface ids */
    CHECK(dc_iid_kind(0x6C14DB80u, 0xA733, 0x11CE) == 1, "IID_IDirectDraw");
    CHECK(dc_iid_kind(0xB3A6F3E0u, 0x2B43, 0x11CF) == 2, "IID_IDirectDraw2");
    CHECK(dc_iid_kind(0x9C59509Au, 0x39BD, 0x11D1) == 4, "IID_IDirectDraw4");
    CHECK(dc_iid_kind(0x15E65EC0u, 0x3B9C, 0x11D2) == 7, "IID_IDirectDraw7");
    CHECK(dc_iid_kind(0x6C14DB81u, 0xA733, 0x11CE) == 101, "IID_IDirectDrawSurface");
    CHECK(dc_iid_kind(0x0B2B8630u, 0xAD35, 0x11D0) == 104, "IID_IDirectDrawSurface4");
    CHECK(dc_iid_kind(0x06675A80u, 0x3B9B, 0x11D2) == 107, "IID_IDirectDrawSurface7");
    CHECK(dc_iid_kind(0x84E63DE0u, 0x46AA, 0x11CF) == 0, "IID_IDirect3D2 is not followed");
    CHECK(dc_surface_kind_for(1) == 101 && dc_surface_kind_for(2) == 101 && dc_surface_kind_for(4) == 104 && dc_surface_kind_for(7) == 107, "surface kind per DirectDraw version");

    /* call counts */
    { DcStat s[3]; int n = 0; DcStat *a, *b;
      a = dc_stat_hit(s, &n, 3, 1, 0x100); a = dc_stat_hit(s, &n, 3, 1, 0x100);
      b = dc_stat_hit(s, &n, 3, 2, 0x100);
      CHECK(a && a->count == 2 && b && b->count == 1 && n == 2, "counts per function and caller");
      dc_stat_hit(s, &n, 3, 2, 0x200);
      CHECK(dc_stat_hit(s, &n, 3, 3, 0x300) == 0 && n == 3, "full table: NULL, nothing overwritten"); }

    /* DEVMODE */
    { unsigned char dm[220] = {0}; DcMode m; unsigned f;
      dm[40] = 0xA0; dm[104] = 32; dm[108] = 0x80; dm[109] = 2; dm[112] = 0xE0; dm[113] = 1; dm[120] = 60;
      dc_devmode(dm, 0, &m, &f);
      CHECK(m.w == 640 && m.h == 480 && m.bpp == 32 && m.hz == 60 && f == 0xA0, "DEVMODEA fields");
      memset(dm, 0, sizeof dm);
      dm[72] = 0xA0; dm[168] = 16; dm[172] = 0x00; dm[173] = 0x0F; dm[176] = 0x70; dm[177] = 0x08; dm[184] = 144;
      dc_devmode(dm, 1, &m, &f);
      CHECK(m.w == 3840 && m.h == 2160 && m.bpp == 16 && m.hz == 144 && f == 0xA0, "DEVMODEW fields (wide names)");
      { DcMode a = { 1, 2, 3, 4 }, b = { 1, 2, 3, 4 }, c = { 1, 2, 3, 5 };
        CHECK(dc_mode_same(&a, &b) && !dc_mode_same(&a, &c), "mode compare includes the refresh rate"); } }

    /* phase 1a: the 4:3 rectangle */
    { static const int cases[][6] = {           /* screen w, h -> x, y, w, h */
          { 3840, 2160, 480,  0, 2880, 2160 }, { 2560, 1440, 320, 0, 1920, 1440 }, { 1920, 1080, 240, 0, 1440, 1080 },
          { 1920, 1200, 160,  0, 1600, 1200 }, { 3440, 1440, 760, 0, 1920, 1440 }, { 1280, 1024,   0, 32, 1280, 960 },
          {  640,  480,   0,  0,  640,  480 }, { 1366,  768, 170, 0, 1024,  768 }, { 1001,  751,   0, 0, 1000,  750 } };
      unsigned i;
      for (i = 0; i < sizeof cases / sizeof *cases; i++) {
          DcRect r = dc_fit43(cases[i][0], cases[i][1]);
          char what[96];
          sprintf(what, "4:3 rectangle in %dx%d (got %d,%d %dx%d)", cases[i][0], cases[i][1], r.x, r.y, r.w, r.h);
          CHECK(r.x == cases[i][2] && r.y == cases[i][3] && r.w == cases[i][4] && r.h == cases[i][5], what);
          CHECK(r.x + r.w <= cases[i][0] && r.y + r.h <= cases[i][1] && !(r.x & 1) && !(r.y & 1) && !(r.w & 1), "4:3 rectangle inside the screen, even");
      }
      { DcRect r = dc_fit43(0, 0); CHECK(!r.w && !r.h, "no screen: empty rectangle"); } }

    /* phase 1a: emulate or pass through */
    CHECK(dc_emulate(1, 640, 480, 3840, 2160), "the video's 640x480 is emulated");
    CHECK(!dc_emulate(1, 3840, 2160, 3840, 2160), "the renderer's request (= target) passes through");
    CHECK(!dc_emulate(0, 640, 480, 3840, 2160), "switched off: passes through");
    CHECK(!dc_emulate(1, 640, 480, 0, 0), "no target known: passes through");
    CHECK(dc_emulate(1, 1920, 1080, 3840, 2160), "a smaller launcher size is emulated too (phase 2 decides more)");

    /* phase 1a: descriptions report the emulated size */
    { unsigned char d[124] = {0};
      *(unsigned*)(d + 12) = 3840; *(unsigned*)(d + 8) = 2160; *(int*)(d + 16) = 7680; *(unsigned*)(d + 84) = 16;
      dc_desc_emulate(d, 640, 480, 16);
      CHECK(*(unsigned*)(d + 12) == 640 && *(unsigned*)(d + 8) == 480 && *(int*)(d + 16) == 1280, "description rewritten to 640x480, pitch 1280 (16 bit)");
      *(unsigned*)(d + 84) = 0;
      dc_desc_emulate(d, 640, 480, 32);
      CHECK(*(int*)(d + 16) == 2560, "no pixel format in the description: pitch from the requested bpp"); }

    /* phase 1b: fullscreen requests become windowed */
    { unsigned char pp[56] = {0};
      *(unsigned*)(pp + 0) = 3840; *(unsigned*)(pp + 4) = 2160; *(unsigned*)(pp + 8) = 22; *(unsigned*)(pp + 24) = 1;
      *(unsigned*)(pp + 48) = 144; *(unsigned*)(pp + 52) = 1;
      CHECK(dc_pp_windowed(pp) == 1 && *(int*)(pp + 32) == 1 && *(unsigned*)(pp + 48) == 0 && *(unsigned*)(pp + 52) == 1, "fullscreen -> windowed, refresh 0, interval one kept");
      CHECK(*(unsigned*)(pp + 0) == 3840 && *(unsigned*)(pp + 4) == 2160 && *(unsigned*)(pp + 8) == 22 && *(unsigned*)(pp + 24) == 1, "size, format and swap effect kept");
      CHECK(dc_pp_windowed(pp) == 0, "a windowed request is left alone");
      *(int*)(pp + 32) = 0; *(unsigned*)(pp + 52) = 2;
      CHECK(dc_pp_windowed(pp) == 1 && *(unsigned*)(pp + 52) == 1, "interval two becomes one (windowed)");
      *(int*)(pp + 32) = 0; *(unsigned*)(pp + 52) = 0x80000000u;
      CHECK(dc_pp_windowed(pp) == 1 && *(unsigned*)(pp + 52) == 0x80000000u, "interval immediate kept"); }
    CHECK(dc_borderless_style(0x00CF0000u | 0x10000000u) == 0x90000000u, "overlapped window -> popup, visible kept");
    CHECK(dc_borderless_style(0x94000000u) == 0x94000000u, "the game's popup window unchanged");
    CHECK(dc_borderless_exstyle(0x00020309u) == 0x8u, "edges off, topmost kept");

    /* phase 2b: the launcher's picture in the monitor (W2: black bars) */
    { static const int cases[][8] = {           /* client w, h, picture w, h -> x, y, w, h */
          { 3840, 2160, 1920, 1080,   0,   0, 3840, 2160 },   /* 1080p on 4K: the whole monitor, 2x */
          { 3840, 2160, 3840, 2160,   0,   0, 3840, 2160 },   /* native */
          { 3840, 2160, 1280, 1024, 570,   0, 2700, 2160 },   /* 5:4 on 16:9: bars left and right */
          { 3840, 2160, 1024,  768, 480,   0, 2880, 2160 },   /* 4:3 on 16:9 */
          { 1920, 1080, 1024,  768, 240,   0, 1440, 1080 },
          { 1920, 1200, 1920, 1080,   0,  60, 1920, 1080 },   /* 16:9 on 16:10: bars top and bottom */
          { 3440, 1440, 2560, 1440, 440,   0, 2560, 1440 } }; /* 16:9 on 21:9 */
      unsigned i;
      for (i = 0; i < sizeof cases / sizeof *cases; i++) {
          DcRect r = dc_fit_aspect(cases[i][0], cases[i][1], cases[i][2], cases[i][3]);
          char what[120];
          sprintf(what, "%dx%d picture in %dx%d (got %d,%d %dx%d)", cases[i][2], cases[i][3], cases[i][0], cases[i][1], r.x, r.y, r.w, r.h);
          CHECK(r.x == cases[i][4] && r.y == cases[i][5] && r.w == cases[i][6] && r.h == cases[i][7], what);
      }
      { DcRect r = dc_fit_aspect(3840, 2160, 0, 0); CHECK(!r.w && !r.h, "no picture size: empty rectangle"); } }

    /* phase 2b: display changes answered without a switch */
    CHECK(dc_cds_hold(1, 1, 0x00180000u, 1920, 1080, 3840, 2160), "DXWrapper's 1080p request on 4K is held");
    CHECK(dc_cds_hold(1, 1, 0x005C0000u, 640, 480, 3840, 2160), "any other size is held");
    CHECK(!dc_cds_hold(1, 1, 0x00180000u, 3840, 2160, 3840, 2160), "the monitor's own size passes");
    CHECK(!dc_cds_hold(1, 0, 0, 0, 0, 3840, 2160), "null DEVMODE (back to the saved mode) passes");
    CHECK(!dc_cds_hold(1, 1, 0x00040000u, 1920, 1080, 3840, 2160), "no size in the fields: passes");
    CHECK(!dc_cds_hold(0, 1, 0x00180000u, 1920, 1080, 3840, 2160), "switched off: passes");
    CHECK(!dc_cds_hold(1, 1, 0x00180000u, 1920, 1080, 0, 0), "no target known: passes");

    /* phase 2c: windowed */
    CHECK(dc_windowed_style(0x00CF0000u) == 0x00CA0000u, "the game's overlapped window: no sizing frame, no maximise box");
    CHECK(dc_windowed_style(0x90000000u) == 0x10CA0000u, "a popup (borderless) window gets its caption back, visible kept");
    {   int work[4] = { 0, 0, 3840, 2088 }, cw, ch, wr[4];          /* 4K with a 72 px taskbar; frame 2/31/2/2 */
        dc_window_place(1920, 1080, work, 2, 31, 2, 2, &cw, &ch, wr);
        CHECK(cw == 1920 && ch == 1080 && wr[0] == 958 && wr[1] == 487 && wr[2] == 2882 && wr[3] == 1600, "1080p window centred on a 4K work area");
        dc_window_place(3840, 2160, work, 2, 31, 2, 2, &cw, &ch, wr);
        CHECK(ch == 2055 && cw == 3653 && wr[1] == 0 && wr[3] == 2088 && wr[0] == 91, "native 4K picture scaled down into the work area, same aspect");
        CHECK(cw * 9 / 16 <= ch && ch <= cw * 9 / 16 + 1, "scaled window keeps 16:9");
        CHECK(wr[2] - wr[0] == cw + 4 && wr[3] - wr[1] == ch + 33, "window = client + frame");
        {   int work2[4] = { -1920, 0, 0, 1040 };                      /* a monitor to the left */
            dc_window_place(1024, 768, work2, 8, 31, 8, 8, &cw, &ch, wr);
            CHECK(cw == 1024 && ch == 768 && wr[0] == -1920 + (1920 - 1040) / 2 && wr[1] == (1040 - 807) / 2, "window on a monitor left of the primary"); }
        dc_window_place(0, 0, work, 2, 31, 2, 2, &cw, &ch, wr);
        CHECK(cw == 640 && ch == 480, "no picture size: 640x480"); }
    {   DcRect q = dc_fit43(3662, 2060), r = dc_map_rect(q, 3662, 2060, 3840, 2160);   /* the video's 4:3 in a scaled-down 4K window */
        CHECK(r.x == 480 && r.y == 0 && r.w == 2879 && r.h == 2160, "4:3 rectangle of the client mapped into the back buffer");
        q = dc_fit43(1856, 1392); r = dc_map_rect(q, 1856, 1392, 3840, 2160);           /* a 4:3 first window: the whole back buffer */
        CHECK(r.x == 0 && r.y == 0 && r.w == 3840 && r.h == 2160, "4:3 window: the video fills the back buffer (scaled to 4:3 by the window)"); }
    {   int x, y;
        dc_cursor_to_screen(960, 540, 1920, 1080, 958, 518, 1920, 1080, &x, &y);
        CHECK(x == 1918 && y == 1058, "game cursor 1:1: offset by the client's origin");
        dc_cursor_to_screen(3839, 2159, 3840, 2160, 88, 31, 3662, 2060, &x, &y);
        CHECK(x == 88 + 3661 && y == 31 + 2059, "game cursor scaled into a smaller client");
        dc_cursor_to_screen(5000, -5, 1920, 1080, 958, 518, 1920, 1080, &x, &y);
        CHECK(x == 958 + 1919 && y == 518, "kept inside the client");
        dc_cursor_to_screen(2038, 987, 0, 0, 86, 31, 3662, 2060, &x, &y);
        CHECK(x == 86 + 2038 && y == 31 + 987, "picture size unknown: offset only"); }
    {   int w = 0, h = 0;
        CHECK(dc_parse_size("1920x1080\r\n", &w, &h) && w == 1920 && h == 1080, "remembered size read");
        CHECK(!dc_parse_size("x1080", &w, &h) && !dc_parse_size("1920 1080", &w, &h) && !dc_parse_size("100x100", &w, &h) && !dc_parse_size("", &w, &h), "bad remembered sizes refused");
        dc_window_default(2088, &w, &h);
        CHECK(h == 1392 && w == 1856, "first start: 4:3, two thirds of the work area's height");
        dc_window_default(600, &w, &h);
        CHECK(h == 480 && w == 640, "first start on a small screen: at least 640x480"); }
    {   /* learned launcher choices: "<Device> <GraphicsMode> <w>x<h>" (seen 2026-12-04: 24 = 1024x768, 30 = 1680x1050, 39 = 3840x2160) */
        char out[4096];
        int w = 0, h = 0, n;
        const char *t = "13 24 1024x768\r\n13 30 1680x1050\r\n", *j = "junk\n7 x\n\n13 30 1680x1050";
        CHECK(dc_modes_find(t, (int)strlen(t), 13, 30, &w, &h) && w == 1680 && h == 1050, "learned choice found");
        CHECK(!dc_modes_find(t, (int)strlen(t), 13, 39, &w, &h) && !dc_modes_find(t, (int)strlen(t), 12, 24, &w, &h), "unknown choice or other device not found");
        n = dc_modes_set(t, (int)strlen(t), 13, 39, 3840, 2160, out, 2048);
        out[n < 0 ? 0 : n] = 0;
        CHECK(n > 0 && !strcmp(out, "13 24 1024x768\r\n13 30 1680x1050\r\n13 39 3840x2160\r\n"), "new choice added last");
        n = dc_modes_set(out, (int)strlen(out), 13, 24, 1280, 960, out + 2048, 2048);
        CHECK(n > 0 && !strncmp(out + 2048, "13 30 1680x1050\r\n13 39 3840x2160\r\n13 24 1280x960\r\n", (size_t)n), "a choice learned again replaces its line");
        n = dc_modes_set(j, (int)strlen(j), 13, 30, 1920, 1080, out, 2048);
        out[n < 0 ? 0 : n] = 0;
        CHECK(n > 0 && !strcmp(out, "13 30 1920x1080\r\n"), "bad lines dropped, no line ending needed");
        CHECK(dc_modes_set("", 0, 13, 39, 3840, 2160, out, 10) == -1, "too small an output refused"); }

    if (!fails) printf("DISPLAY CORE PASSED\n");
    /* [Display] Monitor names (E5) */
    {   char o[40];
        dc_mon_norm("\\\\.\\DISPLAY3", o, sizeof o); CHECK(strcmp(o, "\\\\.\\DISPLAY3") == 0, "monitor: full name kept");
        dc_mon_norm("  display2 ", o, sizeof o); CHECK(strcmp(o, "\\\\.\\display2") == 0, "monitor: prefix added, spaces dropped");
        dc_mon_norm("", o, sizeof o); CHECK(o[0] == 0, "monitor: empty stays empty");
        dc_mon_norm("\\\\.\\", o, sizeof o); CHECK(o[0] == 0, "monitor: prefix alone is empty");
        CHECK(dc_mon_eq("\\\\.\\DISPLAY3", "display3"), "monitor: equal without prefix, case ignored");
        CHECK(!dc_mon_eq("\\\\.\\DISPLAY3", "\\\\.\\DISPLAY31"), "monitor: DISPLAY3 is not DISPLAY31");
        CHECK(!dc_mon_eq("", ""), "monitor: empty never matches");
    }
    return fails ? 1 : 0;
}
