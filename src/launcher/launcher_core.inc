/* launcher_core.inc - plain C, no Windows calls: shared by the launcher (sbm_launcher.c) and its
   offline test (tests/launcher/test_launcher_core.c). docs/LAUNCHER_PLAN.md section 0e, step E.

   - lc_ini_get / lc_ini_set: read and change one key of an ini text in place (6.3): only the value
     of that key changes; comments, order, unknown keys and each line's own ending (CRLF or LF) are
     kept. A missing key is added after the last key line of its section, a missing section at the
     end of the text. Section and key names are compared without case; spaces around '=' are allowed
     (dxwrapper.ini writes "Key = value") and kept.
   - lc_ini_any: a key's value in any section (dxwrapper.ini's keys are unique, their sections vary
     between DXWrapper versions).
   - lc_launcher_cfg: LauncherConfig.ini exactly as GOG's patch.dll writes it (0x100020D0). */

typedef struct { int dev, mode, texel, eax, spin; } LcCfg;

static int lc_lower(int c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }
static int lc_space(int c) { return c == ' ' || c == '\t'; }

/* the [start, end) of the line at p (end before its \r\n or \n) and the start of the next line */
static int lc_line(const char *t, int n, int p, int *end, int *next) {
    int e = p;
    while (e < n && t[e] != '\n') e++;
    *next = e < n ? e + 1 : n;
    if (e > p && t[e - 1] == '\r') e--;
    *end = e;
    return p < n;
}

/* text [a, b) equal to s, case ignored */
static int lc_eq(const char *t, int a, int b, const char *s) {
    int i = 0;
    for (; a < b; a++, i++) if (!s[i] || lc_lower((unsigned char)t[a]) != lc_lower((unsigned char)s[i])) return 0;
    return s[i] == 0;
}

/* a line "[name]": the name's span, else 0 */
static int lc_section(const char *t, int a, int b, int *na, int *nb) {
    while (a < b && lc_space(t[a])) a++;
    if (a >= b || t[a] != '[') return 0;
    {   int c = a + 1, d;
        for (d = c; d < b && t[d] != ']'; d++) ;
        if (d >= b) return 0;
        while (c < d && lc_space(t[c])) c++;
        while (d > c && lc_space(t[d - 1])) d--;
        *na = c; *nb = d;
    }
    return 1;
}

/* a line "key = value": the key's span and the value's span (spaces around both trimmed), else 0;
   comment lines (';' or '#') are not keys */
static int lc_keyline(const char *t, int a, int b, int *ka, int *kb, int *va, int *vb) {
    int e;
    while (a < b && lc_space(t[a])) a++;
    if (a >= b || t[a] == ';' || t[a] == '#' || t[a] == '[') return 0;
    for (e = a; e < b && t[e] != '='; e++) ;
    if (e >= b) return 0;
    *ka = a; *kb = e;
    while (*kb > *ka && lc_space(t[*kb - 1])) (*kb)--;
    if (*kb == *ka) return 0;
    a = e + 1;
    while (a < b && lc_space(t[a])) a++;
    while (b > a && lc_space(t[b - 1])) b--;
    *va = a; *vb = b;
    return 1;
}

/* finds sec/key. Returns 1 and the value's span if found. Also reports where the section is:
   *secAt = the start of the line after the section's last key line (or after its header), -1 if no
   such section. sec = 0: any section (first match). */
static int lc_find(const char *t, int n, const char *sec, const char *key, int *va, int *vb, int *secAt) {
    int p = 0, e, nx, in = (sec == 0), ka, kb, a, b;
    *secAt = -1;
    while (lc_line(t, n, p, &e, &nx)) {
        if (lc_section(t, p, e, &a, &b)) {
            in = sec ? lc_eq(t, a, b, sec) : 1;
            if (in && sec) *secAt = nx;
        } else if (in && lc_keyline(t, p, e, &ka, &kb, &a, &b)) {
            if (sec) *secAt = nx;
            if (lc_eq(t, ka, kb, key)) { *va = a; *vb = b; return 1; }
        }
        p = nx;
    }
    return 0;
}

static int lc_len(const char *s) { int n = 0; while (s[n]) n++; return n; }
static void lc_strcpy_n(char *d, const char *s, int cap) {
    int i = 0;
    if (cap <= 0) return;
    for (; s[i] && i < cap - 1; i++) d[i] = s[i];
    d[i] = 0;
}
static int lc_mem_eq(const char *a, const char *b, int n) { while (n-- > 0) if (*a++ != *b++) return 0; return 1; }

/* the value of sec/key copied to out (cap bytes, always terminated); 0 if the key is missing */
static int lc_ini_get(const char *t, int n, const char *sec, const char *key, char *out, int cap) {
    int va, vb, at, i = 0;
    if (cap > 0) out[0] = 0;
    if (!lc_find(t, n, sec, key, &va, &vb, &at)) return 0;
    for (; va < vb && i < cap - 1; va++) out[i++] = t[va];
    if (cap > 0) out[i] = 0;
    return 1;
}
static int lc_ini_any(const char *t, int n, const char *key, char *out, int cap) {
    return lc_ini_get(t, n, 0, key, out, cap);
}

/* an int value (decimal, optional sign); def when missing or not a number */
static int lc_atoi(const char *s, int def) {
    int v = 0, neg = 0, any = 0;
    while (lc_space(*s)) s++;
    if (*s == '-' || *s == '+') neg = *s++ == '-';
    while (*s >= '0' && *s <= '9') { v = v * 10 + (*s++ - '0'); any = 1; }
    return any ? (neg ? -v : v) : def;
}
static int lc_ini_int(const char *t, int n, const char *sec, const char *key, int def) {
    char v[32];
    return lc_ini_get(t, n, sec, key, v, sizeof v) ? lc_atoi(v, def) : def;
}

/* the line ending used by the line that ends just before position p (or the text's first one) */
static const char *lc_eol_before(const char *t, int n, int p) {
    int i;
    if (p > 0 && p <= n && t[p - 1] == '\n') return (p > 1 && t[p - 2] == '\r') ? "\r\n" : "\n";
    for (i = 0; i < n; i++) if (t[i] == '\n') return (i > 0 && t[i - 1] == '\r') ? "\r\n" : "\n";
    return "\r\n";
}

/* replaces [a, b) with s (sl bytes); returns the new length or -1 if it does not fit in cap */
static int lc_splice(char *t, int n, int cap, int a, int b, const char *s, int sl) {
    int nn = n - (b - a) + sl, i;
    if (nn > cap) return -1;
    if (sl > b - a) for (i = n - 1; i >= b; i--) t[i + sl - (b - a)] = t[i];
    else if (sl < b - a) for (i = b; i < n; i++) t[i + sl - (b - a)] = t[i];
    for (i = 0; i < sl; i++) t[a + i] = s[i];
    return nn;
}

/* sets sec/key = val in the text t (n bytes, cap bytes of room). Returns the new length, -1 if there
   is no room. *changed = 1 if the text changed. */
static int lc_ini_set(char *t, int n, int cap, const char *sec, const char *key, const char *val, int *changed) {
    int va, vb, at, kl = lc_len(key), vl = lc_len(val), sl = lc_len(sec);
    char add[300];
    const char *eol;
    int i = 0, j;
    *changed = 0;
    if (lc_find(t, n, sec, key, &va, &vb, &at)) {
        if (vb - va == vl) {
            for (j = 0; j < vl && t[va + j] == val[j]; j++)
                ;
            if (j == vl) return n;
        }
        *changed = 1;
        return lc_splice(t, n, cap, va, vb, val, vl);
    }
    if (kl + vl + sl + 12 > (int)sizeof add) return -1;
    *changed = 1;
    if (at >= 0) {                                    /* the section exists: after its last key line */
        eol = lc_eol_before(t, n, at);
        if (at == n && n > 0 && t[n - 1] != '\n') {   /* the last line has no ending: give it one first */
            for (j = 0; eol[j]; j++) add[i++] = eol[j];
        }
        for (j = 0; j < kl; j++) add[i++] = key[j];
        add[i++] = '=';
        for (j = 0; j < vl; j++) add[i++] = val[j];
        for (j = 0; eol[j]; j++) add[i++] = eol[j];
        return lc_splice(t, n, cap, at, at, add, i);
    }
    eol = lc_eol_before(t, n, n);                     /* a new section at the end */
    if (n > 0 && t[n - 1] != '\n') for (j = 0; eol[j]; j++) add[i++] = eol[j];
    if (n > 0) for (j = 0; eol[j]; j++) add[i++] = eol[j];
    add[i++] = '[';
    for (j = 0; j < sl; j++) add[i++] = sec[j];
    add[i++] = ']';
    for (j = 0; eol[j]; j++) add[i++] = eol[j];
    for (j = 0; j < kl; j++) add[i++] = key[j];
    add[i++] = '=';
    for (j = 0; j < vl; j++) add[i++] = val[j];
    for (j = 0; eol[j]; j++) add[i++] = eol[j];
    return lc_splice(t, n, cap, n, n, add, i);
}

/* decimal of v into s; returns its length */
static int lc_itoa(int v, char *s) {
    char b[12];
    int i = 0, n = 0;
    unsigned u = v < 0 ? 0u - (unsigned)v : (unsigned)v;
    do { b[i++] = (char)('0' + u % 10); u /= 10; } while (u);
    if (v < 0) s[n++] = '-';
    while (i) s[n++] = b[--i];
    s[n] = 0;
    return n;
}

/* LauncherConfig.ini as GOG's patch.dll writes it: "[Launcher]\r\nDevice=%d\r\nGraphicsMode=%d\r\n
   TexelCenter=%d\r\nEAX=%d\r\nSpinCD=%d\r\n". out needs 128 bytes; returns the length. */
static int lc_launcher_cfg(const LcCfg *c, char *out) {
    static const char *k[5] = { "Device=", "GraphicsMode=", "TexelCenter=", "EAX=", "SpinCD=" };
    int v[5], i, j, n = 0;
    v[0] = c->dev; v[1] = c->mode; v[2] = c->texel; v[3] = c->eax; v[4] = c->spin;
    for (j = 0; "[Launcher]\r\n"[j]; j++) out[n++] = "[Launcher]\r\n"[j];
    for (i = 0; i < 5; i++) {
        for (j = 0; k[i][j]; j++) out[n++] = k[i][j];
        n += lc_itoa(v[i], out + n);
        out[n++] = '\r'; out[n++] = '\n';
    }
    out[n] = 0;
    return n;
}

/* LauncherConfig.ini's five values; 0 if Device or GraphicsMode is missing (then c is untouched
   apart from the defaults TexelCenter 0, EAX 0, SpinCD 0) */
static int lc_launcher_read(const char *t, int n, LcCfg *c) {
    c->texel = lc_ini_int(t, n, "Launcher", "TexelCenter", 0);
    c->eax = lc_ini_int(t, n, "Launcher", "EAX", 0);
    c->spin = lc_ini_int(t, n, "Launcher", "SpinCD", 0);
    c->dev = lc_ini_int(t, n, "Launcher", "Device", -1);
    c->mode = lc_ini_int(t, n, "Launcher", "GraphicsMode", -1);
    return c->dev >= 0 && c->mode >= 0;
}

/* [Display] Mode's value to the launcher's index: 0 borderless (also empty or unknown, as the
   display module reads it), 1 windowed, 2 exclusive */
static int lc_mode_index(const char *v) {
    if (lc_eq(v, 0, lc_len(v), "windowed")) return 1;
    if (lc_eq(v, 0, lc_len(v), "exclusive")) return 2;
    return 0;
}
static const char *lc_mode_name(int i) { return i == 1 ? "windowed" : i == 2 ? "exclusive" : "borderless"; }

/* ---- devices.txt (written by D3d7Lib.dll after Detect, src/device_list.inc; step E2) ----
     device=<record>,<HAL|TnL|other>,<driver GUID or primary>,<modes>
     mode=<record>,<index>,<width>,<height>,<bits per pixel> */
#define LC_MAXDEV  16
#define LC_MAXMODE 1600
typedef struct { int rec, tnl, guid, nmode; } LcDev;            /* guid: has a driver GUID (0 = the NULL primary driver) */
typedef struct { short rec, idx; int w, h, bpp; } LcMode;
typedef struct { int first, ndev, nmode; LcDev dev[LC_MAXDEV]; LcMode mode[LC_MAXMODE]; } LcDevs;

/* the comma-separated numbers after "key=" (up to max); returns how many */
static int lc_nums(const char *t, int a, int b, int *v, int max) {
    int n = 0;
    while (a < b && n < max) {
        while (a < b && (t[a] == ',' || lc_space(t[a]))) a++;
        if (a >= b) break;
        if (t[a] >= '0' && t[a] <= '9') { int x = 0; while (a < b && t[a] >= '0' && t[a] <= '9') x = x * 10 + (t[a++] - '0'); v[n++] = x; }
        else { v[n++] = -1; while (a < b && t[a] != ',') a++; }
    }
    return n;
}

static int lc_devices_parse(const char *t, int n, LcDevs *d) {
    int p = 0, e, nx, ka, kb, va, vb, v[5];
    d->first = -1; d->ndev = 0; d->nmode = 0;
    while (lc_line(t, n, p, &e, &nx)) {
        if (lc_keyline(t, p, e, &ka, &kb, &va, &vb)) {
            if (lc_eq(t, ka, kb, "first") && lc_nums(t, va, vb, v, 1) == 1) d->first = v[0];
            else if (lc_eq(t, ka, kb, "device") && d->ndev < LC_MAXDEV) {
                int c1 = va, c2;                                /* the type and the GUID are words */
                LcDev *o = &d->dev[d->ndev];
                if (lc_nums(t, va, vb, v, 1) == 1 && v[0] >= 0) {
                    while (c1 < vb && t[c1] != ',') c1++;
                    c2 = ++c1;
                    while (c2 < vb && t[c2] != ',') c2++;
                    o->rec = v[0];
                    o->tnl = lc_eq(t, c1, c2, "TnL");
                    c1 = ++c2;
                    while (c2 < vb && t[c2] != ',') c2++;
                    o->guid = !lc_eq(t, c1, c2, "primary");
                    o->nmode = 0;
                    d->ndev++;
                }
            } else if (lc_eq(t, ka, kb, "mode") && d->nmode < LC_MAXMODE && lc_nums(t, va, vb, v, 5) == 5
                       && v[0] >= 0 && v[1] >= 0 && v[2] > 0 && v[3] > 0 && v[4] > 0) {
                LcMode *m = &d->mode[d->nmode++];
                int i;
                m->rec = (short)v[0]; m->idx = (short)v[1]; m->w = v[2]; m->h = v[3]; m->bpp = v[4];
                for (i = 0; i < d->ndev; i++) if (d->dev[i].rec == v[0]) d->dev[i].nmode++;
            }
        }
        p = nx;
    }
    return d->ndev > 0 && d->nmode > 0;
}

/* the record the launcher starts the game with (D2 (b)): the first T&L HAL device of a driver with a
   GUID (DXWrapper's adapter 0, the main monitor). Never a HAL device or the NULL primary driver's: on the
   test PC records 10-12 (NULL HAL, NULL T&L, the first GUID's HAL) crash before a device is made
   (KNOWN_CRASHES #7). -1 if there is none. */
static int lc_pick_device(const LcDevs *d) {
    int i;
    for (i = 0; i < d->ndev; i++) if (d->dev[i].guid && d->dev[i].tnl && d->dev[i].nmode) return d->dev[i].rec;
    return -1;
}

/* 1 if record rec is one of the DX7 renderer's (LauncherConfig.ini Device; the software and DX6
   renderers' records come before them and are not in devices.txt) */
static int lc_is_dx7(const LcDevs *d, int rec) {
    int i;
    for (i = 0; i < d->ndev; i++) if (d->dev[i].rec == rec) return 1;
    return 0;
}

/* GraphicsMode of w x h x bpp in record rec's list; -1 if it has none */
static int lc_find_mode(const LcDevs *d, int rec, int w, int h, int bpp) {
    int i;
    for (i = 0; i < d->nmode; i++)
        if (d->mode[i].rec == rec && d->mode[i].w == w && d->mode[i].h == h && d->mode[i].bpp == bpp) return d->mode[i].idx;
    return -1;
}
/* the size of mode idx of record rec; 0 if none */
static int lc_mode_size(const LcDevs *d, int rec, int idx, int *w, int *h, int *bpp) {
    int i;
    for (i = 0; i < d->nmode; i++)
        if (d->mode[i].rec == rec && d->mode[i].idx == idx) { *w = d->mode[i].w; *h = d->mode[i].h; *bpp = d->mode[i].bpp; return 1; }
    return 0;
}

/* the sizes to offer: record rec's 32-bit modes no larger than the monitor (mw x mh), largest first,
   each once. ok(w, h) = 0 drops a size (exclusive on another monitor: the monitor must have it).
   Returns how many (packed w << 16 | h). */
static int lc_sizes(const LcDevs *d, int rec, int mw, int mh, int (*ok)(int, int), unsigned *out, int max) {
    int i, j, n = 0;
    for (i = 0; i < d->nmode; i++) {
        const LcMode *m = &d->mode[i];
        unsigned k;
        if (m->rec != rec || m->bpp != 32 || m->w > mw || m->h > mh || (ok && !ok(m->w, m->h))) continue;
        k = ((unsigned)m->w << 16) | (unsigned)m->h;
        for (j = 0; j < n && out[j] != k; j++)
            ;
        if (j < n || n >= max) continue;
        out[n++] = k;
    }
    for (i = 1; i < n; i++)                               /* largest area first, then wider first */
        for (j = i; j > 0; j--) {
            unsigned a = out[j - 1], b = out[j];
            unsigned long long sa = (unsigned long long)(a >> 16) * (a & 0xFFFF), sb = (unsigned long long)(b >> 16) * (b & 0xFFFF);
            if (sa > sb || (sa == sb && (a >> 16) >= (b >> 16))) break;
            out[j - 1] = b; out[j] = a;
        }
    return n;
}

/* "16:9", "16:10", "4:3", "5:4", "21:9" when close (3 %: 3440x1440 is sold as 21:9), else the reduced ratio */
static void lc_aspect(int w, int h, char *o) {
    static const int r[][2] = { { 16, 9 }, { 16, 10 }, { 4, 3 }, { 5, 4 }, { 21, 9 }, { 32, 9 }, { 3, 2 } };
    unsigned i;
    int a, b, t;
    for (i = 0; i < sizeof r / sizeof r[0]; i++) {
        long long x = (long long)w * r[i][1] * 100, y = (long long)h * r[i][0] * 100;
        if (x >= y - y * 3 / 100 && x <= y + y * 3 / 100) { o += lc_itoa(r[i][0], o); *o++ = ':'; lc_itoa(r[i][1], o); return; }
    }
    a = w; b = h;
    while (b) { t = a % b; a = b; b = t; }
    if (a < 1) a = 1;
    o += lc_itoa(w / a, o); *o++ = ':'; lc_itoa(h / a, o);
}
