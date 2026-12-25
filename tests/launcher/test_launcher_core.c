/* Offline test of src/launcher/launcher_core.inc (no Windows needed).
   cc tests/launcher/test_launcher_core.c -o build/test_launcher_core && build/test_launcher_core [shipped ini]
   With a path (dist/SoulbringerModern.ini): every [Display] Mode value set and set back gives the
   file byte for byte. Prints ALL PASSED or the failures. */
#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../src/launcher/launcher_core.inc"
static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
typedef unsigned long DWORD;
#define SBM_VERSION "test"
#include "../../src/settings_table.inc"
#include "../../src/launcher/launcher_rows.inc"
#include "../../src/launcher/launcher_saves.inc"

/* every row of every tab read from a file (t), set to each other value and back: byte for byte the
   file; with def = 1 every row read must equal the table's default (the shipped files) */
static void rows_round_trip(const char *t0, int n, int file, int def, const char *what) {
    static char b[200000];
    int p, i, rows = 0, v, x, m, ch;
    LpRow rw[LP_MAXROWS];
    char s[64];
    for (p = 0; p < SM_NPAGES; p++) {
        int nr;
        if (!lp_page_shown(p)) continue;
        nr = lp_rows(p, rw, LP_MAXROWS);
        for (i = 0; i < nr; i++) {
            const LpRow *r = &rw[i];
            if (r->kind == 'h' || r->file != file) continue;
            rows++;
            v = lp_value(r, t0, n);
            if (def) CHECK(r->kind == 't' ? (v == 0 || (lp_ieq(r->key, "Size") && v == 100)) : v == r->def, "%s: [%s] %s reads %d, the table's default is %d", what, r->sec, r->key, v, r->def);
            for (x = r->kind == 'c' ? 0 : r->kind == 'w' ? 0 : -1; x <= (r->kind == 'c' ? r->hi : r->kind == 'w' ? 1 : -1); x++) {
                int other = x;
                if (x < 0) other = r->kind == 't' ? 200 : r->lo + r->step;   /* a slider: one other value */
                memcpy(b, t0, n); m = n;
                lp_write_text(r, other, s, sizeof s); m = lc_ini_set(b, m, sizeof b, r->sec, r->key, s, &ch);
                CHECK(m >= 0 && lp_value(r, b, m) == other, "%s: [%s] %s set to %s reads back %d", what, r->sec, r->key, s, m >= 0 ? lp_value(r, b, m) : -9);
                lp_write_text(r, v, s, sizeof s);
                if (def || lc_ini_get(t0, n, r->sec, r->key, s + 32, 32)) {
                    lp_write_text(r, v, s, sizeof s); m = lc_ini_set(b, m, sizeof b, r->sec, r->key, s, &ch);
                    CHECK(m == n && memcmp(b, t0, n) == 0, "%s: [%s] %s set and set back is not the file byte for byte", what, r->sec, r->key);
                }
            }
        }
    }
    CHECK(rows > (file ? 3 : 40), "%s: only %d rows", what, rows);
}


static int set(char *t, const char *sec, const char *key, const char *val) {
    int ch, n = lc_ini_set(t, (int)strlen(t), 4096, sec, key, val, &ch);
    if (n >= 0) t[n] = 0;
    return ch;
}

/* the save list (launcher_saves.inc): a table like the test folder's (2026-12-25), row 2 deleted */
static void put16(unsigned char *p, unsigned v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); }
static void saves_test(void) {
    static unsigned char b[LS_SIZE], c[LS_SIZE];
    static const char *names[LS_N] = { "new test save", "andrus letter test", "trade window test", "sdfgsdfg",
                                       "another test save from boat, a name of sixty-four characters!!" };
    static const unsigned times[LS_N] = { 0x6b19bb3c, 0x6b235fb0, 0x6b2366b0, 0x6b28790d, 0x6b2db5cb };
    LsSave s[LS_N], e[LS_N];
    char d[32], f[80];
    int i, j, k;
    memset(b, 0, sizeof b);
    for (i = 0; i < LS_N; i++) {
        unsigned char *r = b + i * LS_REC;
        put16(r, (unsigned)i);
        for (j = 0; names[i][j]; j++) put16(r + 2 + 2 * j, (unsigned char)names[i][j]);
        put16(r + 0x82, 1);
        put16(r + 0x84, times[i] & 0xFFFF); put16(r + 0x86, times[i] >> 16);
    }
    CHECK(!ls_parse(b, LS_SIZE - 1, s), "a short save.dat is refused");
    CHECK(ls_parse(b, LS_SIZE, s), "save.dat read");
    for (i = 0; i < LS_N; i++) {
        CHECK(s[i].slot == i && ls_has(&s[i]) && s[i].used == 1 && s[i].time == times[i], "row %d: slot %d time %x", i, s[i].slot, s[i].time);
        for (j = 0; names[i][j] && s[i].name[j] == (unsigned char)names[i][j]; j++) ;
        CHECK(!names[i][j] && !s[i].name[j], "row %d: name", i);
    }
    /* times as the slot files' (UTC-7 on the test PC): 2026-12-24 17:16:11 */
    ls_date(times[4], -7 * 3600, 0, ':', d);
    CHECK(strcmp(d, "2026-12-24 17:16") == 0, "date: %s", d);
    ls_date(times[0], -7 * 3600, 1, '.', d);
    CHECK(strcmp(d, "2026-12-09 13.34.04") == 0, "date with seconds: %s", d);
    ls_date(0, 0, 1, ':', d);
    CHECK(strcmp(d, "1970-01-01 00:00:00") == 0, "epoch: %s", d);
    ls_date(951782400u + 86399, 0, 1, ':', d);
    CHECK(strcmp(d, "2000-02-29 23:59:59") == 0, "leap day: %s", d);
    ls_date(10, -3600, 0, ':', d);
    CHECK(strcmp(d, "1970-01-01 00:00") == 0, "before the epoch kept at it: %s", d);
    /* folder names: no ':', other characters '_', 40 at most */
    ls_folder_name(&s[4], -7 * 3600, f, sizeof f);
    CHECK(strcmp(f, "2026-12-24 17.16.11 slot4 another test save from boat_ a name of s") == 0, "folder: %s", f);
    ls_folder_name(&s[3], -7 * 3600, f, sizeof f);
    CHECK(strcmp(f, "2026-12-20 17.55.41 slot3 sdfgsdfg") == 0, "folder: %s", f);
    /* deleting row 2: only its 136 bytes change, to the game's own empty record */
    memcpy(c, b, sizeof b);
    ls_clear(c, 2);
    for (k = 0; k < LS_SIZE; k++) {
        int in = k >= 2 * LS_REC && k < 3 * LS_REC;
        int want = !in ? b[k] : (k - 2 * LS_REC < 2 ? 0xFF : 0);
        if (c[k] != want) { CHECK(0, "byte %d after deleting row 2: %02x", k, c[k]); break; }
    }
    CHECK(ls_parse(c, LS_SIZE, e) && e[2].slot == -1 && !ls_has(&e[2]) && !e[2].name[0] && !e[2].time, "row 2 empty");
    CHECK(ls_same(&e[1], &s[1]) && ls_same(&e[3], &s[3]) && !ls_same(&e[2], &s[2]), "other rows the same");
}

int main(int argc, char **argv) {
    char t[4096], v[64];
    /* replace a value, keep spaces around '=' and each line's own ending */
    strcpy(t, "[Display]\r\nMode = borderless\nOther=1\r\n");
    CHECK(set(t, "Display", "Mode", "windowed") == 1, "changed");
    CHECK(strcmp(t, "[Display]\r\nMode = windowed\nOther=1\r\n") == 0, "replace: %s", t);
    CHECK(set(t, "Display", "Mode", "windowed") == 0, "unchanged twice");
    /* add a key after the section's last key line, before blank lines and the next section */
    strcpy(t, "[Display]\r\nMode=borderless\r\n\r\n[Interface]\r\nHud=extended\r\n");
    set(t, "Display", "Monitor", "\\\\.\\DISPLAY3");
    CHECK(strcmp(t, "[Display]\r\nMode=borderless\r\nMonitor=\\\\.\\DISPLAY3\r\n\r\n[Interface]\r\nHud=extended\r\n") == 0, "add: %s", t);
    /* LF file stays LF */
    strcpy(t, "[A]\nx=1\n");
    set(t, "A", "y", "2");
    CHECK(strcmp(t, "[A]\nx=1\ny=2\n") == 0, "lf: %s", t);
    /* a missing section at the end; a last line without an ending */
    strcpy(t, "[A]\r\nx=1");
    set(t, "B", "y", "2");
    CHECK(strcmp(t, "[A]\r\nx=1\r\n\r\n[B]\r\ny=2\r\n") == 0, "new section: %s", t);
    strcpy(t, "[A]\r\nx=1");
    set(t, "A", "y", "2");
    CHECK(strcmp(t, "[A]\r\nx=1\r\ny=2\r\n") == 0, "no last ending: %s", t);
    strcpy(t, "");
    set(t, "A", "y", "2");
    CHECK(strcmp(t, "[A]\r\ny=2\r\n") == 0, "empty: %s", t);
    /* same key name in another section is not touched; comments are not keys */
    strcpy(t, "[X]\r\nMode=1\r\n[Display]\r\n;Mode=old\r\nMode=borderless\r\n");
    set(t, "Display", "Mode", "exclusive");
    CHECK(strcmp(t, "[X]\r\nMode=1\r\n[Display]\r\n;Mode=old\r\nMode=exclusive\r\n") == 0, "sections: %s", t);
    /* get, any section, ints */
    strcpy(t, "[Compatibility]\r\nDd7to9                     = 1\r\n[Plugins]\r\nLoadPlugins = 1\r\n");
    CHECK(lc_ini_any(t, (int)strlen(t), "dd7to9", v, sizeof v) && strcmp(v, "1") == 0, "any: %s", v);
    CHECK(lc_ini_int(t, (int)strlen(t), "Plugins", "LoadPlugins", 0) == 1, "int");
    CHECK(lc_ini_int(t, (int)strlen(t), "Plugins", "Missing", 7) == 7, "default");
    /* LauncherConfig.ini as patch.dll writes it (the test PC's file, 72 bytes) */
    {
        LcCfg c = { 13, 39, 0, 0, 0 }, r;
        char o[128];
        int n = lc_launcher_cfg(&c, o);
        CHECK(n == 72 && strcmp(o, "[Launcher]\r\nDevice=13\r\nGraphicsMode=39\r\nTexelCenter=0\r\nEAX=0\r\nSpinCD=0\r\n") == 0, "cfg: %s", o);
        CHECK(lc_launcher_read(o, n, &r) && r.dev == 13 && r.mode == 39, "read back");
        CHECK(!lc_launcher_read("[Launcher]\r\nDevice=13\r\n", 22, &r), "no mode");
    }
    CHECK(lc_mode_index("Windowed") == 1 && lc_mode_index("exclusive") == 2 && lc_mode_index("") == 0 && lc_mode_index("x") == 0, "modes");
    /* devices.txt: parse, the record to start with, modes, sizes, aspects */
    {
        static LcDevs d;
        static char dt[20000];
        FILE *f = fopen("tests/data/launcher_devices_2026-12-12.txt", "rb");
        int n = f ? (int)fread(dt, 1, sizeof dt - 1, f) : 0, w, h, b, k;
        unsigned sz[16];
        if (f) fclose(f);
        CHECK(n > 0 && lc_devices_parse(dt, n, &d), "devices parse");
        CHECK(d.first == 10 && d.ndev == 6 && d.dev[3].rec == 13 && d.dev[3].tnl && d.dev[3].guid && d.dev[3].nmode == 7 && !d.dev[1].guid, "devices fields");
        CHECK(lc_pick_device(&d) == 13, "pick 13, got %d", lc_pick_device(&d));
        CHECK(lc_is_dx7(&d, 13) && lc_is_dx7(&d, 10) && !lc_is_dx7(&d, 9) && !lc_is_dx7(&d, 0), "DX7 records only (10-15 here)");
        CHECK(lc_find_mode(&d, 13, 3840, 2160, 32) == 6 && lc_find_mode(&d, 13, 3840, 2160, 16) == -1, "find mode");
        CHECK(lc_mode_size(&d, 13, 4, &w, &h, &b) && w == 1920 && h == 1080 && b == 32, "mode size");
        k = lc_sizes(&d, 13, 3840, 2160, 0, sz, 16);
        CHECK(k == 5 && sz[0] == (3840u << 16 | 2160) && sz[4] == (640u << 16 | 480), "sizes %d", k);
        k = lc_sizes(&d, 13, 1920, 1080, 0, sz, 16);
        CHECK(k == 3 && sz[0] == (1920u << 16 | 1080), "sizes on a 1080p monitor %d", k);
        { char a[16]; lc_aspect(3840, 2160, a); CHECK(strcmp(a, "16:9") == 0, "%s", a);
          lc_aspect(1680, 1050, a); CHECK(strcmp(a, "16:10") == 0, "%s", a);
          lc_aspect(1280, 1024, a); CHECK(strcmp(a, "5:4") == 0, "%s", a);
          lc_aspect(3440, 1440, a); CHECK(strcmp(a, "21:9") == 0, "%s", a);
          lc_aspect(1366, 768, a); CHECK(strcmp(a, "16:9") == 0, "%s", a); }
        /* only HAL devices or the primary driver's: none (they crash, KNOWN_CRASHES #7) */
        CHECK(lc_devices_parse("device=12,HAL,{X},1\nmode=12,0,640,480,32\n", (int)strlen("device=12,HAL,{X},1\nmode=12,0,640,480,32\n"), &d) && lc_pick_device(&d) == -1, "no HAL");
        CHECK(lc_devices_parse("device=10,TnL,primary,1\nmode=10,0,640,480,32\n", (int)strlen("device=10,TnL,primary,1\nmode=10,0,640,480,32\n"), &d) && lc_pick_device(&d) == -1, "primary only");
        CHECK(!lc_devices_parse("", 0, &d), "empty");
    }
    /* the shipped ini: each mode set and set back is byte for byte the file */
    if (argc > 1) {
        FILE *f = fopen(argv[1], "rb");
        static char a[200000], b[200000];
        int n, m, i, ch;
        char was[64];
        CHECK(f != 0, "open %s", argv[1]);
        if (f) {
            n = (int)fread(a, 1, sizeof a - 1, f); fclose(f);
            CHECK(lc_ini_get(a, n, "Display", "Mode", was, sizeof was), "shipped [Display] Mode");
            for (i = 0; i < 3; i++) {
                memcpy(b, a, n); m = n;
                m = lc_ini_set(b, m, sizeof b, "Display", "Mode", lc_mode_name(i), &ch);
                m = lc_ini_set(b, m, sizeof b, "Display", "Mode", was, &ch);
                CHECK(m == n && memcmp(a, b, n) == 0, "round trip %s", lc_mode_name(i));
            }
            memcpy(b, a, n);
            m = lc_ini_set(b, n, sizeof b, "Display", "Monitor", "\\\\.\\DISPLAY1", &ch);
            CHECK(m > n && lc_ini_get(b, m, "Display", "Monitor", v, sizeof v) && strcmp(v, "\\\\.\\DISPLAY1") == 0, "monitor added");
            CHECK(lc_ini_get(b, m, "Display", "Mode", v, sizeof v) && strcmp(v, was) == 0, "mode kept");
        }
    }
    /* the settings tabs (phase 2): rows from the settings table */
    {
        LpRow rw[LP_MAXROWS];
        int p, n, i, tabs = 0, text = -1;
        char o[64];
        for (p = 0; p < SM_NPAGES; p++) if (lp_page_shown(p)) {
            tabs++;
            n = lp_rows(p, rw, LP_MAXROWS);
            CHECK(n > 0 && n < LP_MAXROWS, "page %s: %d rows", sm_pages[p].name, n);
            for (i = 0; i < n; i++) {
                CHECK(!(rw[i].sec && lp_ieq(rw[i].sec, "Display") && lp_ieq(rw[i].key, "Mode")), "[Display] Mode is on the Play page only");
                CHECK(rw[i].kind != 'a', "no About rows");
                if (rw[i].kind == 'h') CHECK(i + 1 < n && rw[i + 1].kind != 'h', "page %s: a heading with nothing under it", sm_pages[p].name);
            }
            if (lp_is_text_page(p)) text = p;
        }
        CHECK(tabs == 8, "8 settings tabs (all but About), got %d", tabs);
        CHECK(text >= 0 && lp_rows(text, rw, LP_MAXROWS) == ST_NTEXT + LP_SIZE0 && rw[4].depth == 2 && rw[1].depth == 0 && rw[4].par == 3, "Text page: the sizes as a tree");
        CHECK(lp_tval(lp_tpos(0)) == 0 && lp_tval(lp_tpos(50)) == 50 && lp_tval(lp_tpos(600)) == 600 && lp_tval(lp_tpos(155)) == 160 && lp_tpos(600) == LP_TPOS_MAX, "text slider positions");
        CHECK(rw[LP_PRESET].kind == 'c' && rw[LP_PRESET].hi == TP_CUSTOM && !strcmp(rw[LP_PRESET].key, "Preset"), "the presets over the sizes");
        lp_show(&rw[1], 0, 150, o); CHECK(!strcmp(o, "follows (150 %)"), "follows: %s", o);
        lp_show(&rw[1], 200, 200, o); CHECK(!strcmp(o, "200 %"), "size: %s", o);
        lp_label(&rw[1], o, sizeof o); CHECK(!strcmp(o, "Base size"), "Size label: %s", o);
        lp_label(&rw[4], o, sizeof o); CHECK(!strcmp(o, "Main menu"), "MainMenu label: %s", o);
        {   /* the presets: shown instead of the player's sizes, which stay; a size moved makes them the player's own */
            int val[LP_SIZE0 + ST_NTEXT] = { 0 }; char dirty[LP_SIZE0 + ST_NTEXT] = { 0 }; int k, nd = 0;
            val[LP_PRESET] = TP_CUSTOM; val[LP_SIZE0] = 120; val[LP_SIZE0 + 8] = 250;
            CHECK(lp_text_eff(val, LP_SIZE0 + 8) == 250 && lp_text_eff(val, LP_SIZE0 + 10) == 120 && lp_text_eff(val, LP_SIZE0 + ST_JTITLES) == 375, "Custom: the player's sizes");
            CHECK(!lp_text_unpreset(val, dirty) && !dirty[LP_PRESET], "Custom: nothing to take over");
            val[LP_PRESET] = TP_UHD;
            CHECK(lp_text_eff(val, LP_SIZE0 + 8) == 300 && lp_text_eff(val, LP_SIZE0 + 3) == 330 && lp_text_eff(val, LP_SIZE0 + ST_JTITLES) == 450 && val[LP_SIZE0 + 8] == 250, "UHD shown, the player's sizes kept");
            CHECK(lp_text_unpreset(val, dirty) && val[LP_PRESET] == TP_CUSTOM && val[LP_SIZE0] == 300 && val[LP_SIZE0 + 8] == 0 && val[LP_SIZE0 + 3] == 330, "taken over");
            for (k = 0; k < LP_SIZE0 + ST_NTEXT; k++) nd += dirty[k];
            CHECK(dirty[LP_PRESET] && dirty[LP_SIZE0 + 8] && nd == 8, "the changed rows to be written: %d", nd);
        }
        {   LpRow g = { "Interface", "DragGrabMargin", "Grab margin", 0, 0, 's', 0, 'p', 0, 0, 40, 8, 2, -1, 0 };
            lp_show(&g, 8, 0, o); CHECK(!strcmp(o, "8 px"), "px: %s", o);
            CHECK(lp_spos_max(&g) == 20 && lp_sval(&g, lp_spos(&g, 8)) == 8 && lp_sval(&g, 20) == 40, "slider positions");
            CHECK(lp_value(&g, "[Interface]\nDragGrabMargin=99\n", 31) == 40 && lp_value(&g, 0, 0) == 8, "clamped, default without a file");
        }
    }
    if (argc > 1) {
        FILE *f = fopen(argv[1], "rb");
        static char a[200000];
        int n;
        if (f) { n = (int)fread(a, 1, sizeof a - 1, f); fclose(f); rows_round_trip(a, n, 0, 1, argv[1]); }
    }
    if (argc > 2) {
        FILE *f = fopen(argv[2], "rb");
        static char a[200000];
        int n;
        CHECK(f != 0, "open %s", argv[2]);
        if (f) { n = (int)fread(a, 1, sizeof a - 1, f); fclose(f); rows_round_trip(a, n, SM_DXW, 1, argv[2]); }
    }
    saves_test();
    if (fails) { printf("%d FAILED\n", fails); return 1; }
    printf("ALL PASSED\n");
    return 0;
}
