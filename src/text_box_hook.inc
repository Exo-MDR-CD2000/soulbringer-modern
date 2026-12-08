/* text_box_hook.inc: [FontFixes] DescriptionSpacing, the DLL's code patches (DLL only; the layout part is
 * text_box.inc, shared with the harness). docs/DESCRIPTION_SPACING_PLAN.md section 5.
 *
 *  - Wrap: the two line breakers of the scrolling text box store their wrap width,
 *    (right - left) - margin of the box (+0x6C, +0x64, +0x7C), at [ebp-0x30]:
 *      0x5DD82B  89 4D D0 BA FF FF FF FF   mov [ebp-0x30],ecx; mov edx,-1   (box in edi, eax = 0)
 *      0x5E7299  89 55 D0 89 5D E0         mov [ebp-0x30],edx; mov [ebp-0x20],ebx (box in esi, ebx = 0)
 *    Each becomes a call to a stub that asks bx_wrap_width, then does the replaced instructions.
 *    Every register and the flags are kept but the width register.
 *  - Lines: the box's draw (0x445D34) calls 0x446380 (or 0x446C70 for text marked 0x9999) for each
 *    line, box in ecx, at 0x4462FD, 0x44636A and 0x446C61. Each call goes to a stub that notes the
 *    box's rectangle (bx_note) and jumps to the game's function.
 * Every site is byte-checked first (or recognised as our own patch from the first load of this DLL),
 * each one independently; all are put back at unload (the DLL is loaded twice).
 * Installed with the layout or the aspect cap on, whatever the text sizes (the text hook may be off).
 */
#define BH_WRAP1 0x005DD82B
#define BH_WRAP2 0x005E7299
#define BH_LINE  0x00446380
#define BH_LINE2 0x00446C70
#define BH_N 5

static const unsigned char bh_origWrap1[8] = { 0x89, 0x4D, 0xD0, 0xBA, 0xFF, 0xFF, 0xFF, 0xFF };
static const unsigned char bh_origWrap2[6] = { 0x89, 0x55, 0xD0, 0x89, 0x5D, 0xE0 };
static const DWORD bh_site[BH_N] = { BH_WRAP1, BH_WRAP2, 0x004462FD, 0x0044636A, 0x00446C61 };
static const DWORD bh_line[BH_N] = { 0, 0, BH_LINE, BH_LINE2, BH_LINE2 };   /* the call's target at a line site */
static const int   bh_len[BH_N]  = { 8, 6, 5, 5, 5 };
static unsigned char bh_in[BH_N];
DWORD bx_lineFn = BH_LINE, bx_line2Fn = BH_LINE2;

/* the box's width on screen (text_box.inc) for one wrap; box = the text box object */
int __cdecl bx_wrap_box(const unsigned char* box, int game) {
    if (!g_cfgDescSpacing || !readable(box + 0x64, 0x1C)) return game;
    return bx_wrap_width(*(const int*)(box + 0x64), *(const int*)(box + 0x6C), *(const int*)(box + 0x7C), game);
}
/* a box draws a line: note its rectangle for the layout */
void __cdecl bx_note_box(unsigned char* box) {
    if (!readable(box + 0x64, 0x10)) return;
    sd_box((unsigned char*)box);                 /* scroll_drag.inc: [Interface] DragScrollBar */
    if (g_cfgLog) tbx_bar_box((DWORD)box);       /* text_box_log.inc: the scroll bar's measuring lines */
    bx_note(*(const int*)(box + 0x64), *(const int*)(box + 0x68), *(const int*)(box + 0x6C), *(const int*)(box + 0x70));
}

void bx_wrap1_thunk(void);
void bx_wrap2_thunk(void);
void bx_line_thunk(void);
void bx_line2_thunk(void);
__asm__(".intel_syntax noprefix\n"
    ".globl _bx_wrap1_thunk\n"
    "_bx_wrap1_thunk:\n"              /* at 0x5DD82B: ecx = the game's width, edi = the box */
    "  pushfd\n"
    "  pushad\n"
    "  push ecx\n"
    "  push edi\n"
    "  call _bx_wrap_box\n"
    "  add esp, 8\n"
    "  mov [esp+24], eax\n"           /* ecx in the pushad block */
    "  popad\n"
    "  popfd\n"
    "  mov [ebp-0x30], ecx\n"
    "  mov edx, -1\n"
    "  ret\n"
    ".globl _bx_wrap2_thunk\n"
    "_bx_wrap2_thunk:\n"              /* at 0x5E7299: edx = the game's width, esi = the box */
    "  pushfd\n"
    "  pushad\n"
    "  push edx\n"
    "  push esi\n"
    "  call _bx_wrap_box\n"
    "  add esp, 8\n"
    "  mov [esp+20], eax\n"           /* edx in the pushad block */
    "  popad\n"
    "  popfd\n"
    "  mov [ebp-0x30], edx\n"
    "  mov [ebp-0x20], ebx\n"
    "  ret\n"
    ".globl _bx_line_thunk\n"
    "_bx_line_thunk:\n"               /* in place of call 0x446380: ecx = the box (thiscall) */
    "  pushad\n"
    "  push ecx\n"
    "  call _bx_note_box\n"
    "  add esp, 4\n"
    "  popad\n"
    "  jmp DWORD PTR [_bx_lineFn]\n"
    ".globl _bx_line2_thunk\n"
    "_bx_line2_thunk:\n"              /* in place of call 0x446C70 */
    "  pushad\n"
    "  push ecx\n"
    "  call _bx_note_box\n"
    "  add esp, 4\n"
    "  popad\n"
    "  jmp DWORD PTR [_bx_line2Fn]\n"
    ".att_syntax prefix\n");

/* the original bytes of site i */
static void bh_orig(int i, unsigned char* o) {
    int k;
    if (i == 0) { for (k = 0; k < 8; k++) o[k] = bh_origWrap1[k]; return; }
    if (i == 1) { for (k = 0; k < 6; k++) o[k] = bh_origWrap2[k]; return; }
    {   DWORD rel = bh_line[i] - (bh_site[i] + 5);
        o[0] = 0xE8; o[1] = (unsigned char)rel; o[2] = (unsigned char)(rel >> 8); o[3] = (unsigned char)(rel >> 16); o[4] = (unsigned char)(rel >> 24); }
}
/* original bytes, or our own call (E8 + nops) left by the first copy of this DLL */
static int bh_check(int i, const unsigned char* o) {
    const unsigned char* p = (const unsigned char*)bh_site[i]; int k, same = 1, ours = p[0] == 0xE8, n = bh_len[i];
    if (!readable(p, (DWORD)n)) return 0;
    for (k = 0; k < n; k++) if (p[k] != o[k]) same = 0;
    for (k = 5; k < n; k++) if (p[k] != 0x90) ours = 0;
    if (same) return 1;
    if (ours && i < 2) return 2;              /* a wrap site: E8 is never the game's byte there */
    if (ours && i >= 2) {                     /* a line site: our call points outside the exe */
        DWORD t = bh_site[i] + 5 + *(const DWORD*)(p + 1);
        if (t < 0x400000 || t >= 0x1000000) return 2;
    }
    return 0;
}
static void bh_install(void) {
    static const char* const what[BH_N] = { "wrap 0x5DD82B", "wrap 0x5E7299", "line call 0x4462FD", "line call 0x44636A", "line call 0x446C61" };
    void* const to[BH_N] = { (void*)bx_wrap1_thunk, (void*)bx_wrap2_thunk, (void*)bx_line_thunk, (void*)bx_line2_thunk, (void*)bx_line2_thunk };
    int i, n = 0, r[BH_N], first; unsigned char o[8];
    if (!g_cfgDescSpacing && !g_cfgDragScroll) return;
    first = g_cfgDescSpacing ? 0 : 2;          /* [Interface] DragScrollBar alone needs only the line calls (the box) */
    for (i = first; i < BH_N; i++) {          /* all or none: lines moved without the narrower wrap would leave the box */
        bh_orig(i, o);
        r[i] = bh_check(i, o);
        if (!r[i]) { LOG("description box hooks: original bytes did not match at %08X (%s) - NOT installed (DescriptionSpacing and DragScrollBar off)\r\n", bh_site[i], what[i]); return; }
    }
    for (i = first; i < BH_N; i++) {
        if (r[i] == 2) LOG("description box hooks: %s: found an earlier copy of our patch, re-pointing it\r\n", what[i]);
        if (tx_write(bh_site[i], 0xE8, to[i], bh_len[i])) { bh_in[i] = 1; n++; }
    }
    LOG("description box hooks: in at %d of %d sites (%s%s%s)\r\n", n, BH_N - first,
        g_cfgDescSpacing ? "[FontFixes] DescriptionSpacing=1: item descriptions wrapped at the box's width on screen, lines moved by its left edge" : "",
        g_cfgDescSpacing && g_cfgDragScroll ? "; " : "", g_cfgDragScroll ? "[Interface] DragScrollBar=1: its scroll bar dragged with the mouse" : "");
}
static void bh_uninstall(void) {
    int i; unsigned char o[8];
    if (bh_in[2])
        LOG("description box: %u wrap(s) at the box's width on screen, %u letter(s) moved by their box's left edge, %u drag(s) of its scroll bar\r\n", g_bxWraps, g_bxPlaced, g_sdDrags);
    for (i = 0; i < BH_N; i++) if (bh_in[i]) { bh_orig(i, o); tx_restore(bh_site[i], o, bh_len[i]); bh_in[i] = 0; }
}
