/* launcher_rows.inc - the launcher's settings tabs, plain-C part (LAUNCHER_PLAN phase 2, 2026-12-13).
 * The rows come from the settings table (src/settings_table.inc, the in-game menu's own table), so the
 * launcher and the menu show the same settings with the same ranges, defaults and options.
 * Needs settings_table.inc and launcher_core.inc first. Shared with tests/launcher/test_launcher_core.c.
 *
 * Not shown in the launcher: [Display] Mode (the Play page has it, with the monitor and resolution) and
 * the About page's rows (the launcher has its own About page); a heading with no row left under it. */

#define LP_MAXROWS 40
typedef struct {
    const char *sec, *key, *label, *opts, *desc;
    char kind;                 /* 'h' heading, 's' slider, 'w' switch, 'c' choice, 't' a [Text] size */
    char file;                 /* 0 SoulbringerModern.ini, SM_DXW dxwrapper.ini */
    char unit, flags;
    short lo, hi, def, step;
    signed char par;           /* 't': the row of the size it follows (-1 none) */
    signed char depth;         /* 't': its depth in the tree (indent) */
} LpRow;

static int lp_ieq(const char *a, const char *b) {   /* equal, case ignored (ASCII) */
    while (*a && lc_lower((unsigned char)*a) == lc_lower((unsigned char)*b)) { a++; b++; }
    return !*a && !*b;
}
static int lp_is_text_page(int p) { return p >= 0 && p < SM_NPAGES && !sm_pages[p].rows; }
/* a page the launcher shows as a settings tab (not About) */
static int lp_page_shown(int p) {
    int i;
    if (p < 0 || p >= SM_NPAGES) return 0;
    if (!sm_pages[p].rows) return 1;
    for (i = 0; i < sm_pages[p].n; i++) if (sm_pages[p].rows[i].kind != 'h' && sm_pages[p].rows[i].kind != 'a') return 1;
    return 0;
}
static int lp_row_skipped(const SmRowDef *r) {
    return r->kind == 'a' || (r->section && r->key && lp_ieq(r->section, "Display") && lp_ieq(r->key, "Mode"));
}
/* page p's rows into out (at most max); returns how many. The Text page: the presets first (row LP_PRESET), then size i
   of st_text at row i + LP_SIZE0 */
#define LP_PRESET 0
#define LP_SIZE0  1
static void lp_row_from(const SmRowDef *r, LpRow *o) {
    memset(o, 0, sizeof *o);
    o->sec = r->section; o->key = r->key; o->label = r->label; o->opts = r->opts; o->desc = r->desc;
    o->kind = r->kind; o->file = r->file; o->unit = r->unit; o->flags = r->flags;
    o->lo = r->lo; o->hi = r->hi; o->def = r->def; o->step = r->step > 0 ? r->step : 1; o->par = -1;
    if (r->kind == 'c') { o->lo = 0; o->hi = (short)(sm_opt_count(r->opts) - 1); }
}
static int lp_rows(int p, LpRow *out, int max) {
    int i, n = 0;
    if (lp_is_text_page(p)) {
        if (max < 1) return 0;
        lp_row_from(&st_preset_row, &out[n++]);
        for (i = 0; i < ST_NTEXT && n < max; i++, n++) {
            LpRow *o = &out[n];
            memset(o, 0, sizeof *o);
            o->sec = "Text"; o->key = st_text[i].key; o->label = st_text[i].label; o->kind = 't'; o->lo = SM_MIN; o->hi = SM_MAX; o->step = 10; o->unit = '%';
            o->par = (signed char)(st_text[i].parent < 0 ? -1 : st_text[i].parent + LP_SIZE0);
        }
        for (i = LP_SIZE0; i < n; i++) {      /* depth from the parents (st_text is not a plain parent array) */
            int d = 0, k = out[i].par;
            while (k >= 0 && d < 8) { d++; k = out[k].par; }
            out[i].depth = (signed char)d;
        }
        return n;
    }
    if (p < 0 || p >= SM_NPAGES) return 0;
    for (i = 0; i < sm_pages[p].n && n < max; i++) {
        const SmRowDef *r = &sm_pages[p].rows[i];
        if (lp_row_skipped(r)) continue;
        if (r->kind == 'h') {                  /* a heading only when a shown row follows before the next heading */
            int j, any = 0;
            for (j = i + 1; j < sm_pages[p].n && sm_pages[p].rows[j].kind != 'h'; j++) if (!lp_row_skipped(&sm_pages[p].rows[j])) any = 1;
            if (!any) continue;
        }
        lp_row_from(r, &out[n++]);
    }
    return n;
}

/* a row's value from its file's text (t, n bytes; t 0 = no file: the default). Switch 0/1, slider
   clamped to its range, choice the option's index (the default's when the value is none of them),
   a [Text] size as written (0 = follows; clamped like ts_clamp when set) */
static int lp_value(const LpRow *r, const char *t, int n) {
    char v[64];
    int x;
    if (r->kind == 'h') return 0;
    if (!t || !lc_ini_get(t, n, r->sec, r->key, v, sizeof v)) return r->kind == 't' ? 0 : r->def;
    if (r->kind == 'c') { x = sm_opt_find(r->opts, v); return x < 0 ? r->def : x; }
    x = lc_atoi(v, r->kind == 't' ? 0 : r->def);
    if (r->kind == 'w') return x != 0;
    if (r->kind == 't') return x <= 0 ? 0 : x < SM_MIN ? SM_MIN : x > SM_MAX ? SM_MAX : x;
    return x < r->lo ? r->lo : x > r->hi ? r->hi : x;
}
/* the Text page's values in use from the ones kept (val: the presets' row, then the player's own sizes): a preset's,
   or the player's own */
static int lp_text_val(const int *val, int i) {
    return i < LP_SIZE0 ? val[i] : tp_size(val[LP_PRESET], i - LP_SIZE0, val[i]);
}
/* the size row i stands for (sm_eff over the sizes in use) */
static int lp_text_eff(const int *val, int i) {
    int v[ST_NTEXT], k; signed char par[ST_NTEXT];
    for (k = 0; k < ST_NTEXT; k++) { v[k] = lp_text_val(val, k + LP_SIZE0); par[k] = st_text[k].parent; }
    return sm_eff(v, par, i - LP_SIZE0);
}
/* a size moved under a preset: the preset's sizes become the player's own, Custom. Every row it changed is marked in
   dirty; returns 1 when it did */
static int lp_text_unpreset(int *val, char *dirty) {
    int i;
    if (val[LP_PRESET] == TP_CUSTOM) return 0;
    for (i = LP_SIZE0; i < LP_SIZE0 + ST_NTEXT; i++) {
        int v = lp_text_val(val, i);
        if (v != val[i]) { val[i] = v; dirty[i] = 1; }
    }
    val[LP_PRESET] = TP_CUSTOM; dirty[LP_PRESET] = 1;
    return 1;
}
/* the text written for value v (choice: its option's value) */
static void lp_write_text(const LpRow *r, int v, char *out, int cap) {
    char d[40];
    out[0] = 0;
    if (r->kind == 'c') { if (!sm_opt(r->opts, v, out, cap, d, sizeof d)) out[0] = 0; return; }
    if (cap >= 12) lc_itoa(r->kind == 'w' ? v != 0 : v, out);
}
/* a [Text] size on a slider: position 0 = follows, then 50, 60, ... 600 */
#define LP_TPOS_MAX ((SM_MAX - SM_MIN) / 10 + 1)
static int lp_tpos(int v) { return v <= 0 ? 0 : (v - SM_MIN + 5) / 10 + 1; }
static int lp_tval(int pos) { return pos <= 0 ? 0 : SM_MIN + (pos - 1) * 10; }
/* a slider's position count and a value's position (sliders move in their step) */
static int lp_spos_max(const LpRow *r) { return r->kind == 't' ? LP_TPOS_MAX : (r->hi - r->lo) / r->step; }
static int lp_spos(const LpRow *r, int v) { return r->kind == 't' ? lp_tpos(v) : (v - r->lo + r->step / 2) / r->step; }
static int lp_sval(const LpRow *r, int pos) {
    int v;
    if (r->kind == 't') return lp_tval(pos);
    v = r->lo + pos * r->step;
    return v > r->hi ? r->hi : v;
}
/* the value as shown beside its control: "150 %", "8 px", "On"; a [Text] size that follows:
   "follows (150 %)" with eff = the size it stands for (sm_eff) */
static void lp_show(const LpRow *r, int v, int eff, char *out) {
    char d[40], num[16];
    const char *f;
    int i, o = 0;
    out[0] = 0;
    if (r->kind == 'w') { lc_strcpy_n(out, v ? "On" : "Off", 8); return; }
    if (r->kind == 'c') { if (sm_opt(r->opts, v, num, sizeof num, d, sizeof d)) lc_strcpy_n(out, d, 40); return; }
    if (r->kind == 't' && v <= 0) { int k; lc_strcpy_n(out, "follows (", 16); o = 9; lc_itoa(eff, num); for (k = 0; num[k]; k++) out[o++] = num[k]; out[o++] = ' '; out[o++] = '%'; out[o++] = ')'; out[o] = 0; return; }
    f = sm_ufmt(r->unit);                       /* "%d %%", "%d px", ... */
    lc_itoa(v, num);
    for (i = 0; f[i]; i++) {
        if (f[i] == '%' && f[i + 1] == 'd') { int k; for (k = 0; num[k]; k++) out[o++] = num[k]; i++; }
        else if (f[i] == '%' && f[i + 1] == '%') { out[o++] = '%'; i++; }
        else out[o++] = f[i];
    }
    out[o] = 0;
}
/* a row's label: the table's, or a [Text] key made readable ("MainMenu" -> "Main menu"; Size: "Base size", as in the F10 menu) */
static void lp_label(const LpRow *r, char *out, int cap) {
    if (r->label) { lc_strcpy_n(out, r->label, cap); return; }
    if (r->kind == 't' && lp_ieq(r->key, "Size")) { lc_strcpy_n(out, "Base size", cap); return; }
    sm_pretty(r->key, out, cap);
}
