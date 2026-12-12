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

static int set(char *t, const char *sec, const char *key, const char *val) {
    int ch, n = lc_ini_set(t, (int)strlen(t), 4096, sec, key, val, &ch);
    if (n >= 0) t[n] = 0;
    return ch;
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
    if (fails) { printf("%d FAILED\n", fails); return 1; }
    printf("ALL PASSED\n");
    return 0;
}
