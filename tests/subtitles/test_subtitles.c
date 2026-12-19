/* Offline test of src/subtitles.inc ([Interface] Subtitles, LAUNCHER_PLAN 13.7): the language names, the names the
 * game asks for once its letter is changed, our copies' place; built for 32-bit Windows (clang -target
 * i686-pc-windows-msvc) also the DLL part on this program's own imports of CreateFileA, FindFirstFileA and
 * GetFileAttributesA: taken, files read through them, a written index put in our folder and read back from
 * there, put back. Build: cc -O1 -o test_subtitles tests/subtitles/test_subtitles.c -Isrc */
#include <stdio.h>
#include <string.h>
#if defined(_WIN32) && defined(_M_IX86)
#include <windows.h>
static int g_cfgLog;
#define LOG(...) ((void)0)
#define wsprintfA sprintf
#define SUB_IAT_TEST 1
#else
#define SUB_CORE_ONLY
#endif
#include "subtitles.inc"

static int fails;
#define CHECK(c, what) do { if (!(c)) { printf("FAIL %s\n", what); fails++; } } while (0)

int main(void) {
    char o[300]; int f = -1;
    CHECK(sub_lang_find("") == 0 && sub_lang_find(" english ") == 0 && sub_lang_find("French") == 1 && sub_lang_find("dutch\r\n") == 5 && sub_lang_find("klingon") == -1,
          "names: empty = english, case and spaces ignored, unknown -1");
    /* with the letter changed to f (french) the game asks for lang\english\f_*.uni */
    CHECK(sub_lang_map("C:\\Games\\Soulbringer\\data\\lang\\english\\f_obj.uni", 1, o, sizeof o, &f) && strcmp(o, "C:\\Games\\Soulbringer\\data\\lang\\french\\f_obj.uni") == 0
          && strcmp(o + f, "f_obj.uni") == 0, "f_obj.uni -> french\\f_obj.uni, file name found");
    CHECK(sub_lang_map("lang\\English\\S_Stage1.ppu", 4, o, sizeof o, 0) && strcmp(o, "lang\\spanish\\s_Stage1.ppu") == 0, "spanish: case ignored, the name's own case kept");
    CHECK(sub_lang_map("data/lang/english/english_wavs_stage1.uni", 2, o, sizeof o, &f) && strcmp(o, "data/lang\\german\\german_wavs_stage1.uni") == 0 && strcmp(o + f, "german_wavs_stage1.uni") == 0,
          "the spoken lines' text: english_ -> german_");
    CHECK(!sub_lang_map("lang\\english\\e_obj.uni", 1, o, sizeof o, 0), "an English-letter name is not french's");
    CHECK(!sub_lang_map("lang\\english\\f_remap.dat", 1, o, sizeof o, 0), "the keyboard swaps never");
    CHECK(!sub_lang_map("lang\\english\\f_obj.uni", 0, o, sizeof o, 0), "english: nothing");
    CHECK(!sub_lang_map("data\\lang.dat", 1, o, sizeof o, 0) && !sub_lang_map("data\\wavs\\vo\\english\\x.wav", 1, o, sizeof o, 0), "lang.dat and voices untouched");
    CHECK(!sub_lang_map("lang\\english\\sub\\f_obj.uni", 1, o, sizeof o, 0) && !sub_lang_map("data\\xlang\\english\\f_obj.uni", 1, o, sizeof o, 0), "only that folder's files");
    CHECK(!sub_lang_map("lang\\english\\f_obj.uni", 1, o, 12, 0), "too long for the output: left alone");
    CHECK(sub_cache_path("C:\\G\\", 4, "s_obj.ppu", o, sizeof o) && strcmp(o, "C:\\G\\SoulbringerModern\\lang\\spanish\\s_obj.ppu") == 0, "our copies' place");
    CHECK(sub_is_ppu("x\\s_obj.PPU") && !sub_is_ppu("s_obj.uni"), "index files");
#ifdef SUB_IAT_TEST
    {   /* a game folder in the temp folder; the first byte says whose file it is */
        char d[MAX_PATH], p[MAX_PATH + 80]; HANDLE h; DWORD got; char c; WIN32_FIND_DATAA fd;
        static const char* const mk[] = { "lang\\english\\e_obj.uni", "E", "lang\\french\\f_obj.uni", "F", "lang\\french\\f_obj.ppu", "P",
                                          "lang\\french\\f_remap.dat", "R", "lang\\french\\french_wavs_stage1.uni", "W" };
        int i;
        GetTempPathA(MAX_PATH, d); strcat(d, "sbm_subtitles_test\\");
        sprintf(p, "%sSoulbringerModern\\lang\\french\\f_obj.ppu", d); DeleteFileA(p);
        CreateDirectoryA(d, 0); sprintf(p, "%slang", d); CreateDirectoryA(p, 0);
        sprintf(p, "%slang\\english", d); CreateDirectoryA(p, 0); sprintf(p, "%slang\\french", d); CreateDirectoryA(p, 0);
        for (i = 0; i < 10; i += 2) { sprintf(p, "%s%s", d, mk[i]); h = CreateFileA(p, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); WriteFile(h, mk[i + 1], 1, &got, 0); CloseHandle(h); }
        #define FIRST(name) (sprintf(p, "%s%s", d, name), h = CreateFileA(p, GENERIC_READ, 1, 0, OPEN_EXISTING, 0, 0), c = 0, \
                             (h != INVALID_HANDLE_VALUE ? (ReadFile(h, &c, 1, &got, 0), CloseHandle(h)) : 0), c)
        #define WRITE1(name, ch) (sprintf(p, "%s%s", d, name), h = CreateFileA(p, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0), \
                                  (h != INVALID_HANDLE_VALUE ? (WriteFile(h, ch, 1, &got, 0), CloseHandle(h), 1) : 0))
        strcpy(g_subDir, d);
        g_cfgSubtitles = 1;                                  /* french: the game asks for lang\english\f_* */
        CHECK(sub_hooks_install() && sub_slot[0] && sub_slot[1] && sub_slot[2], "IAT: the three import slots taken");
        CHECK(FIRST("lang\\english\\f_obj.uni") == 'F', "IAT: f_obj.uni read from the French folder");
        sprintf(p, "%slang\\english\\f_obj.uni", d);
        CHECK(GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES, "IAT: GetFileAttributesA finds it");
        h = FindFirstFileA(p, &fd);
        CHECK(h != INVALID_HANDLE_VALUE && _stricmp(fd.cFileName, "f_obj.uni") == 0, "IAT: FindFirstFileA finds it");
        if (h != INVALID_HANDLE_VALUE) FindClose(h);
        CHECK(FIRST("lang\\english\\f_obj.ppu") == 0, "IAT: no index of ours yet: none found (the game builds one), the game's own not read");
        CHECK(WRITE1("lang\\english\\f_obj.ppu", "N"), "IAT: a rebuilt index written");
        CHECK(FIRST("lang\\french\\f_obj.ppu") == 'P', "IAT: ... the game's own file untouched");
        CHECK(FIRST("SoulbringerModern\\lang\\french\\f_obj.ppu") == 'N', "IAT: ... it is in SoulbringerModern\\lang\\french");
        CHECK(FIRST("lang\\english\\f_obj.ppu") == 'N', "IAT: ... and read from there");
        CHECK(FIRST("lang\\english\\f_remap.dat") == 0, "IAT: the keyboard swaps not found (as in English)");
        CHECK(FIRST("lang\\english\\english_wavs_stage1.uni") == 'W', "IAT: the spoken lines' text in French");
        CHECK(FIRST("lang\\english\\e_obj.uni") == 'E', "IAT: other files as they are");
        CHECK(sub_hooks_install(), "IAT: a second install changes nothing");
        sub_hooks_uninstall();
        CHECK(!sub_slot[0] && FIRST("lang\\english\\f_obj.uni") == 0, "IAT: put back: the name as it is (no such English file)");
        printf("subtitles: the DLL part checked on 32-bit Windows\n");
    }
#endif
    if (!fails) printf("SUBTITLES PASSED\n");
    return fails ? 1 : 0;
}
