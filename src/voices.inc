/* [Interface] Voices (docs/VOICE_LANGUAGE_PLAN.md, phase V1; 2026-12-25): the spoken lines from another language's
 * folder data\wavs\vo\<language>\, which the player fills from their own retail copy (the digital release has
 * only English voices; the mod ships none). Next start; off under Stock.
 *
 * How: the game builds its voice folder once at start-up from lang.dat (data\wavs\vo\english, 0x3559230). To
 * play a line it makes that folder the current directory (SetCurrentDirectoryA, 0x4513c0/0x451420/0x54b1e3), opens
 * the bare name <name>.wav through its own import of CreateFileA (the C runtime), then goes back to the game folder
 * (0x3559130). So this file also takes the exe's import of SetCurrentDirectoryA: while the current directory is a
 * ...\wavs\vo\english folder, a bare <name>.wav is that folder's file (found by the user's first test, 2026-12-25:
 * no voice path ever reached the hooks; the names
 * come from the loaded list <language>_wavs_stage1.uni (VOICE_LANGUAGE_PLAN 1b), which [Interface] Subtitles
 * already swaps. This file answers, through subtitles.inc's import hooks (sub_voice_hook), each
 * ...\wavs\vo\english\<name>.wav the game asks for (or a bare <name>.wav while it is in that folder) with:
 *   1. ...\wavs\vo\<Voices>\<name>.wav when it exists (the dub's line);
 *   2. else the English file as asked;
 *   3. else (neither has that take: the list is another language's) another take of the same line, the name with
 *      another last letter (ad0011d -> ad0011b), in the dub's folder first, then English: a line never goes
 *      silent because the lists of two languages name different takes.
 * Step 3 also works with Voices=english while Subtitles names another language. lang.dat, the voice buffer, the
 * text and the keys are never changed.
 * With [Debug] Log=1, "voices:" lines: the game's voice folder, how many of the English names the dub has, the
 * first lines opened and every line found nowhere.
 *
 * To remove: this file, its #include, vo_install/vo_uninstall and g_cfgVoices in soulbringer_modern.c,
 * sub_voice_hook in subtitles.inc, the settings row (settings_table.inc), the ini/SETTINGS entries, its part of
 * tests/subtitles/test_subtitles.c. */

/* ---- plain C ---- */
/* in = a path the game opens. 1 when it is a file right in a "wavs\vo\english\" folder ending ".wav": *name = where
   its file name starts, *base = where "wavs\" starts */
static int vo_is_voice(const char *in, int *base, int *name) {
    static const char dir[] = "wavs\\vo\\english\\";
    const char *p, *rest = 0;
    int dn = (int)sizeof dir - 1, n;
    if (!in) return 0;
    for (p = in; *p; p++)
        if ((p == in || p[-1] == '\\' || p[-1] == '/') && sub_lang_eqn(p, dir, dn - 1) && (p[dn - 1] == '\\' || p[dn - 1] == '/')) rest = p;
    if (!rest) return 0;
    for (p = rest + dn; *p; p++) if (*p == '\\' || *p == '/') return 0;
    n = sub_lang_len(rest + dn);
    if (n < 6 || !sub_lang_eqn(rest + dn + n - 4, ".wav", 4)) return 0;
    *base = (int)(rest - in);
    *name = (int)(rest - in) + dn;
    return 1;
}
/* the same file in another voice folder: in's text up to "wavs\", then "wavs\vo\<folder>\<name>" */
static int vo_in_folder(const char *in, int base, int name, const char *folder, char *out, int max) {
    int k = 0, i;
    const char *p;
    for (i = 0; i < base && k < max - 1; i++) out[k++] = in[i];
    for (p = "wavs\\vo\\"; *p && k < max - 1; p++) out[k++] = *p;
    for (p = folder; *p && k < max - 1; p++) out[k++] = *p;
    if (k < max - 1) out[k++] = '\\';
    for (p = in + name; *p && k < max - 1; p++) out[k++] = *p;
    if (*p || k >= max - 1) { out[0] = 0; return 0; }
    out[k] = 0;
    return 1;
}
/* in = a folder (the game's SetCurrentDirectoryA). 1 when it is a "...\wavs\vo\english" folder (a last \ allowed) */
static int vo_is_voice_dir(const char *in) {
    char t[640];
    int n = sub_lang_len(in), b, m;
    if (!in || n <= 0 || n + 8 >= (int)sizeof t) return 0;
    sub_copy(t, in);
    if (t[n - 1] == '\\' || t[n - 1] == '/') n--;
    sub_copy(t + n, "\\xx.wav");
    return vo_is_voice(t, &b, &m);
}
/* a bare file name (no folder, no drive) */
static int vo_is_bare(const char *s) {
    const char *p;
    if (!s || !*s) return 0;
    for (p = s; *p; p++) if (*p == '\\' || *p == '/' || *p == ':') return 0;
    return 1;
}
/* the take letter: the character before ".wav" (a-z), its place in s; -1 when the name has none */
static int vo_take_at(const char *s) {
    int n = sub_lang_len(s);
    char c;
    if (n < 6) return -1;
    c = s[n - 5];
    if (c >= 'A' && c <= 'Z') c += 32;
    return (c >= 'a' && c <= 'z') ? n - 5 : -1;
}

#ifndef SUB_CORE_ONLY
/* ---- the DLL ---- */
static int  g_cfgVoices;                      /* index in sub_lang; 0 = English (the game's own) */
static char g_voDir[600];                     /* the game folder, with its backslash */
static volatile long g_voDub, g_voEn, g_voTake, g_voMiss, g_voN;
static char g_voCwd[600];                     /* the current directory while the game has made it a vo\english folder */
typedef BOOL (WINAPI *VoScd)(const char*);
static VoScd   vo_scd_o;
static void**  vo_scd_slot;
typedef HANDLE (WINAPI *VoFnf)(HANDLE, void*);
typedef BOOL   (WINAPI *VoFc)(HANDLE);

static int vo_exists(const char *p) { return sub_gfa_o && sub_gfa_o(p) != 0xFFFFFFFFu; }
static int vo_put(char *out, int max, const char *p) { if (sub_lang_len(p) >= max) return 0; sub_copy(out, p); return 1; }

/* the line in voice folder <folder>: beside the game's own path, else in the game folder's data\wavs\vo\<folder>\
   (should the game's path point elsewhere, a CD drive's) */
static int vo_try(const char *in, int base, int name, const char *folder, char *out, int max) {
    char t[700], r[700];
    int k;
    if (vo_in_folder(in, base, name, folder, t, sizeof t) && vo_exists(t)) return vo_put(out, max, t);
    k = wsprintfA(r, "%sdata\\", g_voDir);
    if (k <= 0 || k + sub_lang_len(in + base) >= (int)sizeof r) return 0;
    sub_copy(r + k, in + base);
    if (vo_in_folder(r, k, k + (name - base), folder, t, sizeof t) && vo_exists(t)) return vo_put(out, max, t);
    return 0;
}

/* sub_voice_hook: 1 = use out instead of name */
static int vo_resolve(const char *asked, char *out, int max) {
    char alt[700], full[700];
    const char *name = asked;
    int base, nm, at, c;
    const char *dub = g_cfgVoices > 0 ? sub_lang[g_cfgVoices].folder : 0;
    if (!vo_is_voice(name, &base, &nm)) {
        /* a bare name while the game is in the voice folder: that folder's file */
        if (!g_voCwd[0] || !vo_is_bare(asked) || sub_lang_len(g_voCwd) + sub_lang_len(asked) + 2 >= (int)sizeof full) return 0;
        wsprintfA(full, "%s\\%s", g_voCwd, asked);
        if (!vo_is_voice(full, &base, &nm)) return 0;
        name = full;
    }
    if (dub && vo_try(name, base, nm, dub, out, max)) {
        if (++g_voDub <= 20 && g_cfgLog) LOG("voices: %s -> %s\r\n", name, out);
        return 1;
    }
    if (vo_exists(name)) {
        if (++g_voEn <= 20 && g_cfgLog) LOG("voices: %s (English%s)\r\n", name, dub ? ": the dub has no such line" : "");
        return name == full ? vo_put(out, max, name) : 0;
    }
    /* neither has this take: another take of the same line, the dub's first, then English */
    if (sub_lang_len(name) < (int)sizeof alt && (at = vo_take_at(name)) >= 0) {
        int pass;
        for (pass = dub ? 0 : 1; pass < 2; pass++)
            for (c = 'a'; c <= 'z'; c++) {
                sub_copy(alt, name);
                if (c == (alt[at] | 32)) continue;
                alt[at] = (char)c;
                if (pass == 0 ? vo_try(alt, base, nm, dub, out, max) : (vo_exists(alt) && vo_put(out, max, alt))) {
                    if (++g_voTake <= 40 && g_cfgLog) LOG("voices: %s not there: another take, %s\r\n", name, out);
                    return 1;
                }
            }
    }
    if (++g_voMiss <= 40 && g_cfgLog) LOG("voices: %s found nowhere (silent line)\r\n", name);
    return 0;
}

/* the exe's SetCurrentDirectoryA: notes when the game enters a vo\english folder */
static BOOL WINAPI vo_scd(const char *dir) {
    BOOL r = vo_scd_o(dir);
    if (r && dir && vo_is_voice_dir(dir)) {
        int n = sub_lang_len(dir);           /* the game's own folder buffer: a full path (a relative one is not followed) */
        if (n > 2 && n < (int)sizeof g_voCwd && (dir[1] == ':' || (dir[0] == '\\' && dir[1] == '\\'))) {
            sub_copy(g_voCwd, dir);
            if (g_voCwd[n - 1] == '\\' || g_voCwd[n - 1] == '/') g_voCwd[n - 1] = 0;
        } else g_voCwd[0] = 0;
    } else if (r) g_voCwd[0] = 0;
    return r;
}
static int vo_scd_install(void) {
    void **s;
    if (vo_scd_slot) return 1;
    s = sub_find_slot((unsigned char*)GetModuleHandleA(0), "SetCurrentDirectoryA");
    if (!s || *s == (void*)vo_scd) return 0;
    vo_scd_o = (VoScd)*s;
    if (!sub_set_slot(s, (void*)vo_scd)) return 0;
    vo_scd_slot = s;
    return 1;
}
static void vo_scd_uninstall(void) {
    if (vo_scd_slot && *vo_scd_slot == (void*)vo_scd) sub_set_slot(vo_scd_slot, (void*)vo_scd_o);
    vo_scd_slot = 0;
    g_voCwd[0] = 0;
}

/* Log=1: how many of the English names the dub folder has */
static void vo_count(const char *folder) {
    char p[700], q[700];
    unsigned char fd[320];
    VoFnf fnf = (VoFnf)GetProcAddress(GetModuleHandleA("kernel32.dll"), "FindNextFileA");
    VoFc fc = (VoFc)GetProcAddress(GetModuleHandleA("kernel32.dll"), "FindClose");
    HANDLE h;
    int en = 0, both = 0, dub = 0;
    if (!fnf || !fc || !sub_fff_o) return;
    wsprintfA(p, "%sdata\\wavs\\vo\\english\\*.wav", g_voDir);
    h = sub_fff_o(p, fd);
    if (h != (HANDLE)-1) {
        do {
            en++;
            wsprintfA(q, "%sdata\\wavs\\vo\\%s\\%s", g_voDir, folder, (const char*)(fd + 44));
            if (vo_exists(q)) both++;
        } while (fnf(h, fd));
        fc(h);
    }
    wsprintfA(p, "%sdata\\wavs\\vo\\%s\\*.wav", g_voDir, folder);
    h = sub_fff_o(p, fd);
    if (h != (HANDLE)-1) { do dub++; while (fnf(h, fd)); fc(h); }
    LOG("voices: data\\wavs\\vo\\%s has %d files, %d of the %d English names (the others play another take or English)\r\n",
        folder, dub, both, en);
}

#ifndef SUB_IAT_TEST
static void vo_install(const char *dir) {
    int i;
    const char *buf = (const char*)0x3559230u;
    if (g_cfgVoices <= 0 && g_cfgSubtitles <= 0) return;      /* nothing to answer: the game's own voices */
    for (i = 0; dir[i] && i < (int)sizeof g_voDir - 1; i++) g_voDir[i] = dir[i];
    g_voDir[i] = 0;
    if (g_cfgLog && readable(buf, 8)) {
        char b[280]; int k;
        for (k = 0; k < 270 && readable(buf + k, 1) && buf[k]; k++) b[k] = buf[k];
        b[k] = 0;
        LOG("voices: the game's voice folder: %s\r\n", b);
    }
    if (!sub_hooks_install()) {
        if (g_cfgVoices > 0) LOG("voices: [Interface] Voices=%s: the game's file imports not found - English voices\r\n", sub_lang[g_cfgVoices].name);
        return;
    }
    if (!vo_scd_install()) LOG("voices: the game's SetCurrentDirectoryA import not found - lines opened inside the voice folder stay English\r\n");
    sub_voice_hook = vo_resolve;
    if (g_cfgVoices > 0) {
        LOG("voices: [Interface] Voices=%s: each line from data\\wavs\\vo\\%s when it has it, else English\r\n", sub_lang[g_cfgVoices].name, sub_lang[g_cfgVoices].folder);
        if (g_cfgLog) vo_count(sub_lang[g_cfgVoices].folder);
    }
}
static void vo_uninstall(void) {
    if (!sub_voice_hook) return;
    sub_voice_hook = 0;
    vo_scd_uninstall();
    LOG("voices: lines: %d from the dub, %d English, %d another take, %d found nowhere\r\n", (int)g_voDub, (int)g_voEn, (int)g_voTake, (int)g_voMiss);
}
#endif
#endif
