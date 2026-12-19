/* [Interface] Subtitles (LAUNCHER_PLAN 13.6/13.7; 2026-12-18): the game's text in another language, voices and keys
 * kept English, in every display Mode, without the display module.
 *
 * How the game picks its language (SoulbringeVCnoeax.exe, DEVLOG 2026-12-18 "subtitles: the game's language letter"):
 * at start-up 0x686C00 reads data\lang.dat ("english e") and 0x5E2F90 keeps the folder at [0x2B91D90] and the
 * letter at [0x1E786B8] (both malloc'ed strings); the voice folder data\wavs\vo\<folder> is built once from the
 * folder (0x3559230). Text files are opened later as lang\<folder>\<letter>_<name>.uni, and each line is found by
 * its label <letter>_<id> (s_Hx0001). The translated files hold the English line (e_Hx0001) and the translation
 * (f_Hx0001) side by side (Spanish's conversations only s_): so redirecting the files alone shows English or
 * "TEXT ERROR : Script ID ... not found" (the first build, 2026-12-18). The .ppu files are the game's indexes of
 * the .uni files, rebuilt and written when their stored time differs from the .uni's.
 *
 * So: when the game exe starts, this DLL (loaded after lang.dat was read and the voice folder was built, before the
 * text is read) changes the letter in the game's own string, in place ("e" -> "s"), and points the exe's imports of
 * CreateFileA, FindFirstFileA and GetFileAttributesA at its own: lang\english\<letter>_<name> is answered from
 * lang\<language>\<letter>_<name> (english_<name> from <language>_<name>, the spoken lines' text). The folder stays
 * "english": voices, the keyboard (<letter>_remap.dat is not in the English folder, so none is loaded, as in
 * English) and the game's German-only checks (folder compared with "german" at 0x447020 / 0x6379F0) are unchanged.
 * The .ppu indexes are read and written only in SoulbringerModern\lang\<language>\: SetTextFile (0x618214) checks
 * the index with FindFirstFileA (0x618425) and its stored time against the .uni's, and builds a new one when it is
 * missing or differs, so the game's own index files are never read (their labels are e_) nor written. Applies at the next start; nothing under Stock or when
 * lang.dat already names another language.
 *
 * To remove: this file, its #include, the sub_install/sub_uninstall calls and g_cfgSubtitles in
 * soulbringer_modern.c, the settings row (settings_table.inc), the ini/SETTINGS entries, tests/subtitles/. */

/* ---- plain C (tests/subtitles/test_subtitles.c defines SUB_CORE_ONLY) ---- */
typedef struct { const char *name, *folder, *prefix; } SubLang;
static const SubLang sub_lang[] = {
    { "english", "english", "e" }, { "french", "french", "f" }, { "german", "german", "g" },
    { "italian", "italian", "i" }, { "spanish", "spanish", "s" }, { "dutch", "dutch", "d" } };
#define SUB_NLANG ((int)(sizeof sub_lang / sizeof sub_lang[0]))
static int sub_lang_eqn(const char *a, const char *b, int n) {     /* the first n characters, case ignored, / = \ */
    int i;
    for (i = 0; i < n; i++) {
        char x = a[i], y = b[i];
        if (x >= 'A' && x <= 'Z') x += 32;
        if (y >= 'A' && y <= 'Z') y += 32;
        if (x == '/') x = '\\';
        if (y == '/') y = '\\';
        if (x != y || !x) return 0;
    }
    return 1;
}
static int sub_lang_len(const char *s) { int n = 0; while (s[n]) n++; return n; }
/* the language's index in sub_lang (english, the game's own, is 0; empty = 0; -1 unknown) */
static int sub_lang_find(const char *s) {
    int i, a = 0, b;
    while (s[a] == ' ' || s[a] == '\t') a++;
    b = a + sub_lang_len(s + a);
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) b--;
    if (b == a) return 0;
    for (i = 0; i < SUB_NLANG; i++)
        if (sub_lang_len(sub_lang[i].name) == b - a && sub_lang_eqn(s + a, sub_lang[i].name, b - a)) return i;
    return -1;
}
/* in = a path the game opens. With the letter changed, its text files are ...\lang\english\<letter>_<name> (and
   ...\lang\english\english_<name>); out = ...\lang\<folder>\<letter>_<name> (<folder>_<name>), *file = where the
   file name starts in out. 1 = such a file, 0 = anything else (the keyboard swaps <letter>_remap.dat never). */
static int sub_lang_map(const char *in, int lang, char *out, int max, int *file) {
    static const char dir[] = "lang\\english\\";
    const char *p, *name, *rest = 0, *pre;
    int i, k = 0, dn = (int)sizeof dir - 1;
    if (lang <= 0 || lang >= SUB_NLANG || !in) return 0;
    for (p = in; *p; p++)                                         /* the last "lang\english\" after a separator or at the start */
        if ((p == in || p[-1] == '\\' || p[-1] == '/') && sub_lang_eqn(p, dir, dn - 1) && (p[dn - 1] == '\\' || p[dn - 1] == '/')) rest = p;
    if (!rest) return 0;
    name = rest + dn;
    for (p = name; *p; p++) if (*p == '\\' || *p == '/') return 0; /* only files right in the folder */
    pre = sub_lang[lang].prefix;
    if (name[0] && (name[0] | 32) == pre[0] && name[1] == '_') name += 2;
    else if (sub_lang_eqn(name, "english_", 8)) { pre = sub_lang[lang].folder; name += 8; }
    else return 0;
    if (!*name) return 0;
    {   int n = sub_lang_len(name);
        if (n >= 9 && sub_lang_eqn(name + n - 9, "remap.dat", 9)) return 0; }
    for (p = in; p < rest && k < max - 1; p++) out[k++] = *p;
    for (p = "lang\\"; *p && k < max - 1; p++) out[k++] = *p;
    for (p = sub_lang[lang].folder; *p && k < max - 1; p++) out[k++] = *p;
    if (k < max - 1) out[k++] = '\\';
    if (file) *file = k;
    for (p = pre; *p && k < max - 1; p++) out[k++] = *p;
    if (k < max - 1) out[k++] = '_';
    for (i = 0; name[i] && k < max - 1; i++) out[k++] = name[i];
    if (name[i] || k >= max - 1) { out[0] = 0; return 0; }        /* too long: left as it is */
    out[k] = 0;
    return 1;
}
/* our copy's place for a file the game writes (or a .ppu it reads): <dir>SoulbringerModern\lang\<folder>\<file> */
static int sub_cache_path(const char *dir, int lang, const char *file, char *out, int max) {
    const char *parts[5]; int i, k = 0; const char *p;
    parts[0] = dir; parts[1] = "SoulbringerModern\\lang\\"; parts[2] = sub_lang[lang].folder; parts[3] = "\\"; parts[4] = file;
    for (i = 0; i < 5; i++) for (p = parts[i]; *p; p++) { if (k >= max - 1) { out[0] = 0; return 0; } out[k++] = *p; }
    out[k] = 0;
    return 1;
}
static void sub_copy(char *d, const char *s) { while ((*d++ = *s++) != 0) ; }
static int sub_is_ppu(const char *s) {
    int n = sub_lang_len(s);
    return n >= 4 && sub_lang_eqn(s + n - 4, ".ppu", 4);
}

#ifndef SUB_CORE_ONLY
/* ---- the DLL ---- */
typedef HANDLE (WINAPI *SubCfa)(const char*, DWORD, DWORD, void*, DWORD, DWORD, HANDLE);
typedef HANDLE (WINAPI *SubFff)(const char*, void*);
typedef DWORD  (WINAPI *SubGfa)(const char*);
typedef BOOL   (WINAPI *SubCda)(const char*, void*);
static int     g_cfgSubtitles;                 /* index in sub_lang; 0 = the game's own */
static char    g_subDir[600];                  /* the game folder, with its backslash (SoulbringerModern\lang\ is under it) */
static SubCfa  sub_cfa_o;
static SubFff  sub_fff_o;
static SubGfa  sub_gfa_o;
static void**  sub_slot[3];                    /* the exe's import slots, while ours */
static void*   sub_was[3];
static char*   sub_letter;                     /* the game's own language letter (its string), while changed */
static volatile long g_subN, g_subW, g_subMiss;

/* debug (Log=1, 2026-12-18, item descriptions stayed English): every text-file name the game asks for, with the
   game's language letter at that moment; repeats of the same call left out, at most 600 lines */
static volatile long g_subTr;
static void sub_trace(const char* api, const char* name, int write) {
    static char last[300]; static const char* lastApi;
    const char* p; int hit = 0, i; char let = '?';
    if (!g_cfgLog || !name || g_subTr >= 600) return;
    for (p = name; *p; p++)
        if (sub_lang_eqn(p, "lang", 4) || sub_lang_eqn(p, ".uni", 4) || sub_lang_eqn(p, ".ppu", 4)) { hit = 1; break; }
    if (!hit) return;
    for (i = 0; name[i] && last[i] == name[i] && i < (int)sizeof last - 1; i++) ;
    if (api == lastApi && !name[i] && !last[i]) return;
    for (i = 0; name[i] && i < (int)sizeof last - 1; i++) last[i] = name[i];
    last[i] = 0; lastApi = api;
#ifndef SUB_IAT_TEST
    {   char* const* lp = (char* const*)0x1E786B8u;
        if (readable(lp, 4) && *lp && readable(*lp, 1)) let = **lp; }
#endif
    g_subTr++;
    LOG("subtitles trace: %s%s %s (letter %c)\r\n", api, write ? " write" : "", name, let);
}
/* the file to use for a name the game asks for: 1 = out, 0 = the name as it is */
static int sub_resolve(const char* name, int write, char* out, int max) {
    char t[600], c[700];
    int file;
    if (g_cfgSubtitles <= 0 || !sub_lang_map(name, g_cfgSubtitles, t, sizeof t, &file)) return 0;
    if (write || sub_is_ppu(t)) {
        if (!sub_cache_path(g_subDir, g_cfgSubtitles, t + file, c, sizeof c)) return 0;
        if (write) {                                   /* the game's rebuilt index: into our folder */
            char d[700];
            SubCda cd = (SubCda)GetProcAddress(GetModuleHandleA("kernel32.dll"), "CreateDirectoryA");
            if (cd) {
                wsprintfA(d, "%sSoulbringerModern", g_subDir); cd(d, 0);
                wsprintfA(d, "%sSoulbringerModern\\lang", g_subDir); cd(d, 0);
                wsprintfA(d, "%sSoulbringerModern\\lang\\%s", g_subDir, sub_lang[g_cfgSubtitles].folder); cd(d, 0);
            }
            if (sub_lang_len(c) >= max) return 0;
            sub_copy(out, c);
            if (++g_subW <= 20 && g_cfgLog) LOG("subtitles: %s written as %s\r\n", name, out);
            return 1;
        }
        if (sub_lang_len(c) >= max) return 0;           /* an index only from our folder: none there = the game builds one (0x618425) */
        sub_copy(out, c);
        return 1;
    }
    if (sub_gfa_o(t) != 0xFFFFFFFFu) {
        if (sub_lang_len(t) >= max) return 0;
        sub_copy(out, t);
        return 1;
    }
    if (++g_subMiss <= 10 && g_cfgLog) LOG("subtitles: %s: %s not there\r\n", name, t);
    return 0;
}
static HANDLE WINAPI sub_cfa(const char* name, DWORD acc, DWORD share, void* sa, DWORD disp, DWORD fl, HANDLE tmpl) {
    char to[700];
    int write = (acc & 0x40000000 /*GENERIC_WRITE*/) || disp == 1 /*CREATE_NEW*/ || disp == 2 /*CREATE_ALWAYS*/ || disp == 5 /*TRUNCATE_EXISTING*/;
    sub_trace("CreateFileA", name, write);
    if (sub_resolve(name, write, to, sizeof to)) {
        if (!write && ++g_subN <= 40 && g_cfgLog) LOG("subtitles: %s -> %s\r\n", name, to);
        return sub_cfa_o(to, acc, share, sa, disp, fl, tmpl);
    }
    return sub_cfa_o(name, acc, share, sa, disp, fl, tmpl);
}
static HANDLE WINAPI sub_fff(const char* name, void* data) {
    char to[700];
    sub_trace("FindFirstFileA", name, 0);
    return sub_fff_o(sub_resolve(name, 0, to, sizeof to) ? to : name, data);
}
static DWORD WINAPI sub_gfa(const char* name) {
    char to[700];
    sub_trace("GetFileAttributesA", name, 0);
    return sub_gfa_o(sub_resolve(name, 0, to, sizeof to) ? to : name);
}

/* an exe's import slot of KERNEL32!<fn>, found by name (or by value without import names) */
static void** sub_find_slot(unsigned char* b, const char* fn) {
    DWORD nt, rva; unsigned char* d;
    void* k = (void*)GetProcAddress(GetModuleHandleA("kernel32.dll"), fn);
    if (!b || *(unsigned short*)b != 0x5A4D) return 0;
    nt = *(DWORD*)(b + 0x3C);
    rva = *(DWORD*)(b + nt + 128);
    if (!rva) return 0;
    for (d = b + rva; *(DWORD*)(d + 12); d += 20) {
        const char* dn = (const char*)(b + *(DWORD*)(d + 12));
        DWORD* names = *(DWORD*)d ? (DWORD*)(b + *(DWORD*)d) : 0;
        void** slots = (void**)(b + *(DWORD*)(d + 16));
        int i;
        if ((dn[0] | 32) != 'k' || (dn[1] | 32) != 'e' || (dn[2] | 32) != 'r' || (dn[3] | 32) != 'n' || (dn[4] | 32) != 'e' || (dn[5] | 32) != 'l' || dn[6] != '3' || dn[7] != '2') continue;
        for (i = 0; slots[i]; i++) {
            if (names && !(names[i] & 0x80000000u)) {
                const char* n = (const char*)(b + names[i] + 2);
                int j = 0;
                while (fn[j] && n[j] == fn[j]) j++;
                if (!fn[j] && !n[j]) return &slots[i];
            } else if (k && slots[i] == k) return &slots[i];
        }
    }
    return 0;
}
static int sub_set_slot(void** s, void* v) {
    DWORD old;
    if (!s || !VirtualProtect(s, 4, 0x04 /*PAGE_READWRITE*/, &old)) return 0;
    *s = v;
    VirtualProtect(s, 4, old, &old);
    return 1;
}
/* the exe's three imports pointed at ours (all or none); 1 = done */
static int sub_hooks_install(void) {
    static const char* const fn[3] = { "CreateFileA", "FindFirstFileA", "GetFileAttributesA" };
    void* hk[3];
    unsigned char* exe = (unsigned char*)GetModuleHandleA(0);
    int i;
    hk[0] = (void*)sub_cfa; hk[1] = (void*)sub_fff; hk[2] = (void*)sub_gfa;
    if (sub_slot[0]) return 1;
    for (i = 0; i < 3; i++) {
        sub_slot[i] = sub_find_slot(exe, fn[i]);
        if (!sub_slot[i] || *sub_slot[i] == hk[i]) { sub_slot[0] = sub_slot[1] = sub_slot[2] = 0; return 0; }
        sub_was[i] = *sub_slot[i];
    }
    sub_cfa_o = (SubCfa)sub_was[0]; sub_fff_o = (SubFff)sub_was[1]; sub_gfa_o = (SubGfa)sub_was[2];
    for (i = 0; i < 3; i++)
        if (!sub_set_slot(sub_slot[i], hk[i])) {
            while (--i >= 0) sub_set_slot(sub_slot[i], sub_was[i]);
            sub_slot[0] = sub_slot[1] = sub_slot[2] = 0;
            return 0;
        }
    return 1;
}
static void sub_hooks_uninstall(void) {
    int i;
    for (i = 0; i < 3; i++)
        if (sub_slot[i] && *sub_slot[i] != sub_was[i]) sub_set_slot(sub_slot[i], sub_was[i]);
    sub_slot[0] = sub_slot[1] = sub_slot[2] = 0;
}

#ifndef SUB_IAT_TEST
/* the game's language strings (0x5E2F90 stores them; its two stores checked first) */
#define SUB_FOLDER_PTR 0x2B91D90u
#define SUB_LETTER_PTR 0x1E786B8u
static const unsigned char sub_store_folder[6] = { 0x89, 0x35, 0x90, 0x1D, 0xB9, 0x02 };   /* 0x5E2FE6 mov [0x2B91D90], esi */
static const unsigned char sub_store_letter[6] = { 0x89, 0x35, 0xB8, 0x86, 0xE7, 0x01 };   /* 0x5E3017 mov [0x1E786B8], esi */
static int sub_same(const unsigned char* a, const unsigned char* b, int n) { while (n--) if (*a++ != *b++) return 0; return 1; }
/* Three text tables are loaded by the game's start-up (0x587620) before the renderer DLL, so with the English letter:
   items obj.uni and labels panel.uni of the manager [0x359F508] (+0, +4; 0x681160 -> 0x6814A0) and the actions
   objact.uni of [0x365EA1C] (0x68F430 -> 0x40D8D0); panel and objact are read from their file at each line, by
   the name and offsets kept at load (user's test 2026-12-18: item names, descriptions, "Weight" English). Each is
   loaded again by the game's own SetTextFile (0x681080, thiscall, the name), now with the language's letter; only
   a table whose file is still lang\english\e_<name>, all code checked first. */
typedef void (__thiscall *SubSetText)(void* self, const char* name);
static const unsigned char sub_settext_code[14] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x10, 0x8B, 0x45, 0x08, 0x85, 0xC0, 0x74, 0x06, 0x50 };
static const unsigned char sub_mgr_store[6]     = { 0x89, 0x0D, 0x08, 0xF5, 0x59, 0x03 };   /* 0x6811CD mov [0x359F508], ecx */
static const unsigned char sub_act_owner[5]     = { 0xB9, 0x1C, 0xEA, 0x65, 0x03 };         /* 0x68F441 mov ecx, 0x365EA1C */
static int sub_reload(void* tbl, const char* name) {
    static const char pre[] = "lang\\english\\e_";
    const char* f; int n = (int)sizeof pre - 1, k = sub_lang_len(name);
    if (!tbl || !readable(tbl, 24)) return 0;
    f = *(const char* const*)tbl;
    if (!f || !readable(f, n + k + 1) || !sub_lang_eqn(f, pre, n) || !sub_lang_eqn(f + n, name, k) || f[n + k]) return 0;
    ((SubSetText)0x681080u)(tbl, name);
    f = *(const char* const*)tbl;
    LOG("subtitles: %s loaded again (the game loaded it before this DLL): %s\r\n", name, f && readable(f, 4) ? f : "?");
    return 1;
}
static void sub_reload_early(void) {
    void** mgr;
    if (!readable((const void*)0x681080, 14) || !sub_same((const unsigned char*)0x681080, sub_settext_code, 14)
        || !readable((const void*)0x6811CD, 6) || !sub_same((const unsigned char*)0x6811CD, sub_mgr_store, 6)
        || !readable((const void*)0x68F441, 5) || !sub_same((const unsigned char*)0x68F441, sub_act_owner, 5)) {
        LOG("subtitles: the game's start-up text code is not as expected - items, labels and actions stay English\r\n");
        return;
    }
    mgr = *(void***)0x359F508u;
    if (mgr && readable(mgr, 8)) { sub_reload(mgr[0], "obj.uni"); sub_reload(mgr[1], "panel.uni"); }
    sub_reload(*(void**)0x365EA1Cu, "objact.uni");
}
static void sub_install(const char* dir) {
    const char *folder;
    char *letter;
    int i;
    if (g_cfgSubtitles <= 0) return;
    for (i = 0; dir[i] && i < (int)sizeof g_subDir - 1; i++) g_subDir[i] = dir[i];
    g_subDir[i] = 0;
    if (!readable((const void*)0x5E2FE6, 6) || !readable((const void*)0x5E3017, 6)
        || !sub_same((const unsigned char*)0x5E2FE6, sub_store_folder, 6) || !sub_same((const unsigned char*)0x5E3017, sub_store_letter, 6)) {
        LOG("subtitles: [Interface] Subtitles=%s: the game's language code is not as expected - the game's own language\r\n", sub_lang[g_cfgSubtitles].name);
        return;
    }
    folder = *(const char**)SUB_FOLDER_PTR;
    letter = *(char**)SUB_LETTER_PTR;
    if (!folder || !letter || !readable(folder, 8) || !readable(letter, 2)) {
        LOG("subtitles: [Interface] Subtitles=%s: data\\lang.dat not read yet - the game's own language\r\n", sub_lang[g_cfgSubtitles].name);
        return;
    }
    if (sub_lang_len(folder) != 7 || !sub_lang_eqn(folder, "english", 7) || letter[1] || (letter[0] != 'e' && letter[0] != sub_lang[g_cfgSubtitles].prefix[0])) {
        LOG("subtitles: [Interface] Subtitles=%s: data\\lang.dat names \"%s %s\", not English - left as the game has it\r\n", sub_lang[g_cfgSubtitles].name, folder, letter);
        return;
    }
    if (!sub_hooks_install()) {
        LOG("subtitles: [Interface] Subtitles=%s: the game's file imports not found - the game's own language\r\n", sub_lang[g_cfgSubtitles].name);
        return;
    }
    letter[0] = sub_lang[g_cfgSubtitles].prefix[0];
    sub_letter = letter;
    sub_reload_early();
    LOG("subtitles: [Interface] Subtitles=%s: the game's text from data\\lang\\%s\\%s_* (language letter e -> %s; folder, voices and keys English; rebuilt indexes in SoulbringerModern\\lang\\%s)\r\n",
        sub_lang[g_cfgSubtitles].name, sub_lang[g_cfgSubtitles].folder, sub_lang[g_cfgSubtitles].prefix, sub_lang[g_cfgSubtitles].prefix, sub_lang[g_cfgSubtitles].folder);
}
/* FreeLibrary: the exe must not call into this DLL after it is gone, nor look for text this DLL no longer finds */
static void sub_uninstall(void) {
    if (sub_letter && readable(sub_letter, 2) && sub_letter[0] == sub_lang[g_cfgSubtitles].prefix[0]) sub_letter[0] = 'e';
    sub_letter = 0;
    sub_hooks_uninstall();
}
#endif
#endif
