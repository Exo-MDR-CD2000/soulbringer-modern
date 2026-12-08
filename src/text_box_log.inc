/* text_box_log.inc: item description spacing, phase 0 (log only, [Debug] Log=1; 2026-12-07;
 * docs/DESCRIPTION_SPACING_PLAN.md). DLL only.
 *
 * The scrolling text box that draws item descriptions (draw 0x445D34, one line per 0x446380,
 * or 0x446C70 for text marked 0x9999) sends its glyphs through draw glyph 0x433714 like every
 * text, so tx_glyph sees them: the return address tells the box's path, and draw glyph keeps
 * the caller's edi at [ebp-0x250] (0x446380 holds the box there) and ebx at [ebp-0x258]
 * (0x446C70). For each box drawn in a frame we gather the glyphs; at EndFrame one
 * "text box:" line is written whenever a box's rectangle, cached wrap size, scroll position
 * or drawn glyphs change.
 *
 * Box fields: +0x08 scroll position (index of the first line drawn), +0x48 font,
 * +0x64..+0x70 rectangle (left, top, right, bottom; game screen coordinates),
 * +0x1CC/+0x1D0 width/height the lines were last laid out for (0x586E10, 0x587F50).
 *
 * Memory: a fixed table of TBX_N records (about 300 bytes); nothing allocated.
 * Removal: this file, its #include and the calls tbx_glyph (tx_glyph) and tbx_frame
 * (hook_pre at EndFrame) in soulbringer_modern.c.
 */
#define TBX_N      4
#define TBX_LINES  200            /* at most this many lines a session */
#define TBX_RET1   0x446772       /* 0x446380 (one line) -> draw glyph */
#define TBX_RET2   0x446DE0       /* 0x446C70 (text marked 0x9999) -> draw glyph */

typedef struct {
    DWORD box, path;
    int   n, x0, x1, y0, y1, ylast, lines;   /* this frame: glyphs, drawn x extent, first and last pen y, lines */
    DWORD sig;                               /* last logged state */
} TbxRec;

static TbxRec g_tbx[TBX_N];
static int    g_ntbx, g_tbxLogged;
static void   tbx_bar_box(DWORD box);   /* the scroll bar measuring lines, below */

/* called from tx_glyph for every glyph (ebp = draw glyph's frame) */
static void tbx_glyph(DWORD ebp) {
    DWORD ret = *(DWORD*)(ebp + 4), box, path;
    TbxRec* r = 0;
    int i, x, y, xr;
    if (ret == TBX_RET1) { box = *(DWORD*)(ebp - 0x250); path = 1; }
    else if (ret == TBX_RET2) { box = *(DWORD*)(ebp - 0x258); path = 2; }
    else return;
    if (!box || !readable((const void*)box, 0x1D4)) return;
    for (i = 0; i < g_ntbx; i++) if (g_tbx[i].box == box) { r = &g_tbx[i]; break; }
    if (!r) {
        if (g_ntbx >= TBX_N) return;
        r = &g_tbx[g_ntbx++];
        r->box = box; r->sig = 0;
    }
    x = *(int*)(ebp + 0xC); y = *(int*)(ebp + 0x10); xr = *(int*)(ebp - 0x4C);   /* pen x, pen y, right edge */
    if (r->n == 0) { r->x0 = x; r->x1 = xr; r->y0 = y; r->ylast = y; r->lines = 1; }
    else {
        if (x < r->x0) r->x0 = x;
        if (xr > r->x1) r->x1 = xr;
        if (y != r->ylast) { r->lines++; r->ylast = y; }
    }
    r->y1 = y;
    r->path = path;
    tbx_bar_box(box);
    r->n++;
}

/* EndFrame: one line per box whose state changed; boxes not drawn this frame are forgotten */
static void tbx_frame(void) {
    int i, j;
    for (i = j = 0; i < g_ntbx; i++) {
        TbxRec* r = &g_tbx[i];
        if (!r->n) continue;                       /* not drawn this frame */
        if (readable((const void*)r->box, 0x1D4)) {
            const unsigned char* b = (const unsigned char*)r->box;
            int L = *(const int*)(b + 0x64), T = *(const int*)(b + 0x68), R = *(const int*)(b + 0x6C), B = *(const int*)(b + 0x70);
            int cw = *(const int*)(b + 0x1CC), ch = *(const int*)(b + 0x1D0), scroll = *(const int*)(b + 0x08);
            DWORD font = *(const DWORD*)(b + 0x48);
            int lh = 0, gap = 0, sp = 0;
            DWORD sig = 2166136261u;
            int k, v[12];
            if (font && readable((const void*)font, 0x30)) { lh = *(const int*)(font + 0x18); gap = *(const int*)(font + 0x20); sp = *(const int*)(font + 0x2C); }
            v[0] = L; v[1] = T; v[2] = R; v[3] = B; v[4] = cw; v[5] = ch; v[6] = scroll; v[7] = r->n; v[8] = r->x0; v[9] = r->x1; v[10] = r->lines; v[11] = (int)r->path;
            for (k = 0; k < 12; k++) sig = (sig ^ (DWORD)v[k]) * 16777619u;
            if (sig != r->sig && g_tbxLogged < TBX_LINES) {
                int sw = readable((const void*)0x367370C, 4) ? *(const int*)0x367370C : 0;
                int sh = readable((const void*)0x3673708, 4) ? *(const int*)0x3673708 : 0;
                g_tbxLogged++;
                LOG("text box: %08X path %u rect x %d..%d y %d..%d (%d x %d), laid out for %d x %d, font %08X line %d+%d spacing %d, scroll %d: "
                    "%d glyph(s) in %d line(s), pen y %d..%d, drawn x %d..%d (%d of %d), screen %dx%d, frame %u%s\r\n",
                    r->box, r->path, L, R, T, B, R - L, B - T, cw, ch, font, lh, gap, sp, scroll,
                    r->n, r->lines, r->y0, r->y1, r->x0, r->x1, r->x1 - r->x0, R - L, sw, sh, g_endFrames,
                    g_tbxLogged == TBX_LINES ? " (last text box line)" : "");
            }
            r->sig = sig;
        }
        r->n = 0;
        if (i != j) g_tbx[j] = *r;
        j++;
    }
    g_ntbx = j;
}

/* ---- scroll bar, measuring step (phase 1c-0; 2026-12-07; DESCRIPTION_SPACING_PLAN section 7) ----
 * The bar's thumb is a 6-vertex sprite of texture slot 0x62 drawn through 0x4A9195 (session 27004 at
 * 1080p: 32 x 27 px at x 1717..1749, its top from y 227 at scroll 0 to y 658 at the end). Each EndFrame
 * with a description box drawn: one "scroll bar:" line when the scroll position, the line count, the
 * thumb, the game's mouse buttons or (while a button is held) the cursor change: the box's first ten
 * words (to find the field the bar keeps), the thumb rectangle, the game cursor {x, y} and its button
 * bytes (0x3559114 +12). At most TBX_BAR_LINES lines. Fed by tbx_sprite (process_pending) and
 * tbx_bar_box (the per-line hook of [FontFixes] DescriptionSpacing, or tbx_glyph). */
#define TBX_BAR_LINES 400
static float g_tbxTh[4];                      /* this frame's thumb: x0, x1, y0, y1 (game screen px) */
static int   g_tbxThN, g_tbxBarLogged;
static DWORD g_tbxBarBox, g_tbxBarFrame, g_tbxBarSig;

static void tbx_bar_box(DWORD box) { g_tbxBarBox = box; g_tbxBarFrame = g_endFrames + 1; }   /* EndFrame raises g_endFrames before tbx_bar_frame looks */

static void tbx_sprite(const Pending* p) {
    int k; const float* v = p->v;
    if (p->caller != 0x4A9195 || p->a1 != 0x62 || p->n != 6) return;
    g_tbxTh[0] = g_tbxTh[2] = 1e30f; g_tbxTh[1] = g_tbxTh[3] = -1e30f;
    for (k = 0; k < 6; k++) {
        float x = v[k*8], y = v[k*8+1];
        if (x < g_tbxTh[0]) g_tbxTh[0] = x; if (x > g_tbxTh[1]) g_tbxTh[1] = x;
        if (y < g_tbxTh[2]) g_tbxTh[2] = y; if (y > g_tbxTh[3]) g_tbxTh[3] = y;
    }
    g_tbxThN++;
}

static void tbx_bar_frame(void) {
    const unsigned char* b = (const unsigned char*)g_tbxBarBox;
    const unsigned char* btn = (const unsigned char*)0x3559120;
    int cx, cy, k, w[10], held, th[4];
    DWORD sig = 2166136261u;
    if (g_tbxBarFrame != g_endFrames || !b || !readable(b, 0x28) || !readable(btn, 4) || g_tbxBarLogged >= TBX_BAR_LINES) { g_tbxThN = 0; return; }
    cx = EXE_CURSOR[0]; cy = EXE_CURSOR[1];
    held = btn[0] | btn[1] << 8 | btn[2] << 16;
    for (k = 0; k < 10; k++) w[k] = *(const int*)(b + 4 * k);
    for (k = 0; k < 4; k++) th[k] = g_tbxThN ? (int)g_tbxTh[k] : 0;
    for (k = 2; k < 10; k++) sig = (sig ^ (DWORD)w[k]) * 16777619u;
    for (k = 0; k < 4; k++) sig = (sig ^ (DWORD)th[k]) * 16777619u;
    sig = (sig ^ (DWORD)held) * 16777619u;
    if (held) { sig = (sig ^ (DWORD)cx) * 16777619u; sig = (sig ^ (DWORD)cy) * 16777619u; }
    if (sig != g_tbxBarSig) {
        g_tbxBarSig = sig;
        g_tbxBarLogged++;
        LOG("scroll bar: box %08X scroll %d lines %d, thumb %s%d..%d x %d..%d, cursor %d,%d buttons %06X, words %08X %08X %08X %08X %08X %08X %08X %08X %08X %08X, frame %u%s\r\n",
            g_tbxBarBox, w[2], w[6], g_tbxThN ? "" : "(not drawn) ", th[0], th[1], th[2], th[3], cx, cy, held,
            w[0], w[1], w[2], w[3], w[4], w[5], w[6], w[7], w[8], w[9], g_endFrames,
            g_tbxBarLogged == TBX_BAR_LINES ? " (last scroll bar line)" : "");
    }
    g_tbxThN = 0;
}

/* Scroll bar sprites traced (Log=1; 2026-12-08, the user: what is the black box below the thumb?).
 * The sprite routine 0x4A9120 (AddTri at 0x4A918F, return 0x4A9195) has no direct callers in the
 * exe: it gets the sprite record in ebx (+0x02/+0x06/+0x0A/+0x0E u, +0x12/+0x16/+0x1A/+0x1E v of
 * the four corners in texels, +0x20 the page) and the screen corners in ebp. For the description's
 * thumb (page 0x62) and the black box (page 0x4D at texel 250, 1) one "sprite trace:" line each with
 * the record, the 0x40 bytes before it and up to 12 return addresses into the exe found on the
 * game's stack (each checked: a call instruction ends right before it). At most TBX_TR_LINES lines,
 * one per new record pointer. frame = hook_pre's frame (the stub's pushad: ebx = frame[-5],
 * ebp = frame[-7]). Nothing allocated. */
#define TBX_TR_LINES 6
static DWORD g_tbxTrSeen[TBX_TR_LINES];
static int   g_tbxTrN;

static int tbx_is_ret(DWORD r) {
    const unsigned char* p = (const unsigned char*)r;
    if (r < 0x401006 || r >= 0x6B6000 || !readable(p - 7, 7)) return 0;
    if (p[-5] == 0xE8) return 1;                                         /* call rel32 */
    if (p[-2] == 0xFF && (p[-1] & 0x38) == 0x10) return 1;               /* call reg / [reg] */
    if (p[-3] == 0xFF && (p[-2] & 0x38) == 0x10) return 1;               /* call [reg+d8] */
    if (p[-6] == 0xFF && (p[-5] & 0x38) == 0x10) return 1;               /* call [reg+d32] / [abs] */
    if (p[-7] == 0xFF && (p[-6] & 0x38) == 0x10) return 1;               /* call [reg*s+d32] */
    return 0;
}

__attribute__((noinline)) static void tbx_trace(const DWORD* frame, DWORD caller, const DWORD* a) {
    const unsigned char* s = (const unsigned char*)frame[-5];
    const DWORD* st = frame + 2;
    char buf[640]; int n = 0, k, found = 0;
    if (caller != 0x4A9195 || (a[1] != 0x62 && a[1] != 0x4D) || g_tbxTrN >= TBX_TR_LINES || !readable(s - 0x40, 0x64)) return;
    if (s[0x20] != (unsigned char)a[1]) return;
    if (a[1] == 0x4D && (*(const short*)(s + 2) != 250 || *(const short*)(s + 0x12) != 1)) return;   /* only the black box */
    for (k = 0; k < g_tbxTrN; k++) if (g_tbxTrSeen[k] == (DWORD)s) return;
    g_tbxTrSeen[g_tbxTrN++] = (DWORD)s;
    n += wsprintfA(buf + n, "sprite trace: page %02X record %08X (ebp %08X) u", s[0x20], (DWORD)s, frame[-7]);
    for (k = 0; k < 4; k++) n += wsprintfA(buf + n, " %d", *(const short*)(s + 2 + 4 * k));
    n += wsprintfA(buf + n, " v");
    for (k = 0; k < 4; k++) n += wsprintfA(buf + n, " %d", *(const short*)(s + 0x12 + 4 * k));
    n += wsprintfA(buf + n, "; record words");
    for (k = 0; k < 9; k++) n += wsprintfA(buf + n, " %08X", *(const DWORD*)(s + 4 * k));
    n += wsprintfA(buf + n, "; before it");
    for (k = 16; k > 0; k--) n += wsprintfA(buf + n, " %08X", *(const DWORD*)(s - 4 * k));
    n += wsprintfA(buf + n, "; returns");
    for (k = 0; k < 400 && found < 12 && readable(st + k, 4); k++)
        if (tbx_is_ret(st[k])) { n += wsprintfA(buf + n, " %08X", st[k]); found++; }
    LOG("%s\r\n", buf);
}
