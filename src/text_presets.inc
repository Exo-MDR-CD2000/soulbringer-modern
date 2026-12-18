/* text_presets.inc - [Text] Preset (2026-12-16, user): ready-made sets of every text size for the common
 * resolutions. Plain C, shared by the DLL (font_places.inc, the sizes used), the F10 menu and the launcher
 * (settings_table.inc, the sizes shown), so they can never disagree.
 *
 * UHD: the sizes the user tuned in game at 3840 x 2160; QHD and FHD: those scaled by the screen's lines (2/3,
 * 1/2; calculated, not yet seen in game). In ts_key's order (font_places.inc), 0 = follows its parent, as in the
 * ini. Custom: the sizes of the ini's own keys, which a preset leaves as they are. */
#ifndef TEXT_PRESETS_INC
#define TEXT_PRESETS_INC
enum { TP_ORIGINAL, TP_FHD, TP_QHD, TP_UHD, TP_CUSTOM, TP_N };
#define TP_SIZES 20
static const char* const tp_name[TP_N] = { "Original", "FHD", "QHD", "UHD", "Custom" };
static const short tp_table[TP_CUSTOM][TP_SIZES] = {
    /*             Size Tool Menus Main Save Opt Scr Char Jour JTit Map Cred Spell Game Conv Hud Name Msg Place Combat */
    /* Original */ { 100, 0,   0,   0,   0,   0,  0,   0,   0, 100, 0,  0,    0,   0,   0,   0,  0,   0,   0,   0 },
    /* FHD */      { 150, 0,   0, 160,   0,   0,  0, 140,   0,   0, 0,  0,  140,   0,   0,   0,  0,   0, 160, 200 },
    /* QHD */      { 200, 0,   0, 220,   0,   0,  0, 180,   0,   0, 0,  0,  180,   0,   0,   0,  0,   0, 220, 270 },
    /* UHD */      { 300, 0,   0, 330,   0,   0,  0, 270,   0,   0, 0,  0,  270,   0,   0,   0,  0,   0, 330, 400 },
};
/* the preset a text names (case and spaces around it ignored); anything else, or nothing: Custom */
static int tp_find(const char* s) {
    int p, k;
    while (*s == ' ' || *s == '\t') s++;
    for (p = 0; p < TP_N; p++) {
        for (k = 0; tp_name[p][k] && ((s[k] | 0x20) == (tp_name[p][k] | 0x20)); k++) ;
        if (tp_name[p][k]) continue;
        while (s[k] == ' ' || s[k] == '\t') k++;
        if (!s[k]) return p;
    }
    return TP_CUSTOM;
}
/* size i of preset p; own = the ini's own value for it (Custom) */
static int tp_size(int p, int i, int own) {
    return p >= 0 && p < TP_CUSTOM && i >= 0 && i < TP_SIZES ? tp_table[p][i] : own;
}
#endif
