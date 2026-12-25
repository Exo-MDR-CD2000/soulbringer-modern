/* Offline test of the plain-C part of src/sysinfo.inc: user and computer names hidden in log
   lines, Windows names by version, graphics vendors, MB from 64-bit sizes.
   Run: cc -O1 -o test_sysinfo tests/log/test_sysinfo.c -Isrc
   Prints SYSINFO PASSED (exit 0) or the failures. */
#include <stdio.h>
#include <string.h>
#define SI_TEST
#include "sysinfo.inc"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static const char* m(const char* in) {
    static char out[400];
    si_mask(in, out, sizeof out);
    return out;
}

int main(void) {
    char small[12];
    si_set_name(0, "Wanderer");
    si_set_name(1, "wanderer");          /* the same name again: ignored */
    si_set_name(2, "DESKTOP-AB12CD");
    CHECK(si_name[1][0] == 0, "duplicate name ignored");

    /* paths under \Users\ */
    CHECK(!strcmp(m("proxy:   C:\\Users\\Wanderer\\Documents\\Soulbringer\\D3d7Lib.dll\r\n"),
                  "proxy:   C:\\Users\\<user>\\Documents\\Soulbringer\\D3d7Lib.dll\r\n"), "profile path: %s", m("proxy:   C:\\Users\\Wanderer\\Documents\\x"));
    CHECK(!strcmp(m("D:\\users\\Someone Else\\Games\\x.log"), "D:\\users\\<user>\\Games\\x.log"), "another user, with a space: %s", m("D:\\users\\Someone Else\\Games\\x.log"));
    CHECK(!strcmp(m("C:/Users/Bob/OneDrive/game"), "C:/Users/<user>/OneDrive/game"), "forward slashes: %s", m("C:/Users/Bob/OneDrive/game"));
    CHECK(!strcmp(m("C:\\Documents and Settings\\Al\\My Documents"), "C:\\Documents and Settings\\<user>\\My Documents"), "XP profile: %s", m("C:\\Documents and Settings\\Al\\My Documents"));
    CHECK(!strcmp(m("\"C:\\Users\\Bob\" done"), "\"C:\\Users\\<user>\" done"), "quoted: %s", m("\"C:\\Users\\Bob\" done"));
    CHECK(!strcmp(m("C:\\Users\\"), "C:\\Users\\"), "nothing after Users");
    CHECK(!strcmp(m("folder users\\ here"), "folder users\\ here"), "not a profile path");

    /* names as whole words anywhere */
    CHECK(!strcmp(m("E:\\wanderer-games\\Soulbringer"), "E:\\<user>-games\\Soulbringer"), "user name in another folder: %s", m("E:\\wanderer-games\\Soulbringer"));
    CHECK(!strcmp(m("\\\\DESKTOP-AB12CD\\share\\game"), "\\\\<pc>\\share\\game"), "computer name: %s", m("\\\\DESKTOP-AB12CD\\share\\game"));
    CHECK(!strcmp(m("Wandererged Wanderer2 xWanderer"), "Wandererged Wanderer2 xWanderer"), "only whole words: %s", m("Wandererged Wanderer2 xWanderer"));
    CHECK(!strcmp(m("ALL PASSED, texture 1B7917AA"), "ALL PASSED, texture 1B7917AA"), "ordinary text untouched");

    /* no overflow */
    si_mask("C:\\Users\\Wanderer\\Documents\\long", small, sizeof small);
    CHECK(strlen(small) == sizeof small - 1, "cut at the buffer: %s", small);

    /* short names are not hidden (they would match ordinary words) */
    si_set_name(0, "A");
    CHECK(si_name[0][0] == 0, "one-letter name ignored");

    /* Windows names */
    CHECK(!strcmp(si_win_name(10, 0, 19045), "Windows 10"), "Windows 10");
    CHECK(!strcmp(si_win_name(10, 0, 22631), "Windows 11"), "Windows 11 reports 10.0");
    CHECK(!strcmp(si_win_name(6, 1, 7601), "Windows 7"), "Windows 7");
    CHECK(!strcmp(si_win_name(5, 1, 2600), "Windows XP"), "Windows XP");

    /* vendors from PCI ids */
    CHECK(!strcmp(si_vendor("PCI\\VEN_10DE&DEV_2B85&SUBSYS_1"), "NVIDIA"), "NVIDIA");
    CHECK(!strcmp(si_vendor("PCI\\VEN_1002&DEV_13C0"), "AMD"), "AMD");
    CHECK(!strcmp(si_vendor("PCI\\ven_8086&dev_9bc5"), "Intel"), "Intel, lower case");
    CHECK(!strcmp(si_vendor("ROOT\\BasicDisplay"), "unknown"), "no vendor id");

    /* sizes */
    CHECK(si_mb(0x80000000u, 0) == 2048, "2 GB");
    CHECK(si_mb(0xFAEE0000u, 3) == 16302, "16 GB card: %u", si_mb(0xFAEE0000u, 3));

    if (fails) { printf("%d failure(s)\n", fails); return 1; }
    printf("SYSINFO PASSED\n");
    return 0;
}
