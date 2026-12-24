/* World diagnostics for Log + FrameCapture. Sharp character options share the sorted hook.
   Addresses below are for the 32-bit GOG executable and original D3d7Lib. */
static DWORD wd_target(DWORD site) {
    const unsigned char* p = (const unsigned char*)site;
    DWORD rel;
    if (!readable(p, 5) || p[0] != 0xe8) return 0;
    memcpy(&rel, p + 1, 4);
    return site + 5 + rel;
}

/* The stub adds one word before the export's return address. Both game
   helpers save four registers, then reserve 34h / 24ch bytes respectively. */
static DWORD wd_parent(const DWORD* frame, DWORD locals, DWORD helper) {
    const DWORD* slot = frame + 2 + 4 + locals / 4;
    DWORD ret = readable(slot, 4) ? *slot : 0;
    return ret >= 0x400005 && ret < 0x700000 && wd_target(ret - 5) == helper ? ret : 0;
}

/* Keep one entry per real export in g_cap. Attach sorted quads to their
   Add call when Commit arrives. The game fills several materials at once. */
static DWORD wd_batch, wd_add[60], wd_count, wd_dropped;
static const float* wd_buffer[60];
static int wd_open;
static Cap wd_quads[1024];
static void wd_character(int idx, DWORD caller, const DWORD* frame) {
    const DWORD* a = frame + 2;
    DWORD m = a[1], n = a[2], q;
    const float* v;
    Cap* c;
    if (a[0] != 2 || m < 0x1c || m >= 0x3c) return;
    if (idx == IDX_AddTriToOrderTable && caller == 0x552d40) {
        if (!wd_open) {
            wd_open = 1;
            ++wd_batch;
            memset(wd_add, 0, sizeof wd_add);
        }
        if (!g_ncap || g_capDropped) return;
        c = &g_cap[g_ncap-1];
        if (c->idx != idx || c->caller != caller || c->a1 != m) return;
        wd_buffer[m] = 0;
        wd_add[m] = g_ncap;
        c->batch = wd_batch;
        c->parent = wd_parent(frame, 0x24c, 0x552c50);
        return;
    }
    if (idx != IDX_CommitTriToOrderTable || caller != 0x553283) return;
    wd_open = 0;
    if (!wd_add[m]) return;
    c = &g_cap[wd_add[m]-1];
    wd_add[m] = 0;
    if (!n || n > 72 || (n & 1) || c->a2 != n) return;
    /* Use the real Add return from hook_post, as the game does at 552D45.
       Each pair of triangles uses six consecutive 32-byte vertices. */
    v = wd_buffer[m];
    wd_buffer[m] = 0;
    if (!readable(v, n * 96)) return;
    if (wd_count + n/2 > 1024) { wd_dropped += n/2; return; }
    c->firstQuad = wd_count;
    c->quads = n/2;
    for (q = 0; q < n/2; ++q, v += 48) cap_bounds(&wd_quads[wd_count++], v, 6);
}

static __attribute__((noinline)) void wd_detail(const Cap* c) {
    DWORD q;
    char f[8][32];
    if (c->idx == IDX_AddTri && c->caller == 0x42c76b)
        LOG("        particle parent=%08X\r\n", c->parent);
    if (!c->batch) return;
    LOG("        character batch=%u parent=%08X m=%X quads=%u%s\r\n",
        c->batch, c->parent, c->a1, c->quads, c->quads ? "" : " unavailable");
    for (q = 0; q < c->quads; ++q) {
        const Cap* p = &wd_quads[c->firstQuad + q];
        LOG("          quad %u x %s..%s y %s..%s uv %s..%s, %s..%s\r\n", q,
            ftoa(p->minx,f[0]), ftoa(p->maxx,f[1]), ftoa(p->miny,f[2]), ftoa(p->maxy,f[3]),
            ftoa(p->minu,f[4]), ftoa(p->maxu,f[5]), ftoa(p->minv,f[6]), ftoa(p->maxv,f[7]));
    }
}

/* Observe the original state application including its cached fast path.
   Each site is an E8 to the same thiscall routine (ECX, state, id, ret 8).
   Duplicate the arguments, preserve the result and flags, then return as it did.
   At 9616 ESI is the sorted entry, with bucket and material at +4 and +8. */
static const DWORD wd_sites[] = { 0x3c8f, 0x3fb7, 0x9616, 0xa69a, 0xb1ea };
DWORD wd_apply;
void __cdecl wd_probe(void);
#include "sharp_characters.inc"
#include "sharp_movement_trail.inc"
typedef struct {
    DWORD site, bucket, id, mat, value[3];
    long hr[3];
} WdFilter;
static WdFilter wd_filters[512];
static DWORD wd_samples, wd_skipped;
static int wd_ready;
void __cdecl wd_read(DWORD ret, DWORD state, DWORD id, DWORD entry) {
    typedef long (WINAPI *GetStage)(void*, DWORD, DWORD, DWORD*);
    DWORD base = (DWORD)g_orig, site = ret - base - 5;
    DWORD table, bucket;
    WdFilter* sample;
    void* dev;
    GetStage get;
    if (GetCurrentThreadId() != g_mainThread) return;
    if (ch_active && site == 0x9616) ch_begin(entry);
    if (!g_cfgLog || !g_capturing) return;
    table = fp_gv(base + 0x786c0);
    if (!table || state < table || (state-table) % 0x950) return;
    bucket = (state-table) / 0x950;
    if (bucket != 1 && bucket != 2) return;
    if (wd_samples >= 512) { ++wd_skipped; return; }
    sample = &wd_filters[wd_samples++];
    sample->site = site;
    sample->bucket = bucket;
    sample->id = id;
    sample->mat = site == 0x9616 && readable((void*)entry, 12) ? *(DWORD*)(entry+8) : 0;
    dev = (void*)fp_gv(base + 0x21fc8);
    get = readable(dev, 4) && readable(*(void**)dev, 0x94) ? (GetStage)(*(void***)dev)[36] : 0;
    memset(sample->value, 0xff, sizeof sample->value);
    memset(sample->hr, 0xff, sizeof sample->hr);
    if (!get) return;
    sample->hr[0] = get(dev, 0, 17, &sample->value[0]);
    sample->hr[1] = get(dev, 0, 16, &sample->value[1]);
    sample->hr[2] = get(dev, 0, 18, &sample->value[2]);
}

static void wd_dump(void) {
    DWORD i;
    if (mt_active || g_cfgSharpMovementTrail)
        LOG("movement trail active=%d candidates=%u matched=%u sharpQuads=%u restoredRuns=%u errors=%u pending=%u\r\n",
            mt_active, mt_candidates, mt_seen, mt_sharp, mt_restored, mt_errors, mt_count);
    LOG("world probes=%s samples=%u skipped=%u droppedQuads=%u\r\n",
        wd_ready ? "active" : "unavailable", wd_samples, wd_skipped, wd_dropped);
    for (i = 0; i < wd_samples; ++i) {
        const WdFilter* s = &wd_filters[i];
        LOG("  filter site=%X b=%u id=%X sortedMat=%X min=%u mag=%u mip=%u hr=%08X/%08X/%08X\r\n",
            s->site, s->bucket, s->id, s->mat, s->value[0], s->value[1], s->value[2],
            s->hr[0], s->hr[1], s->hr[2]);
    }
}
__asm__(
    ".intel_syntax noprefix\n.text\n.globl _wd_probe\n_wd_probe:\n"
    "  push DWORD PTR [esp+8]\n  push DWORD PTR [esp+8]\n"
    "  call DWORD PTR [_wd_apply]\n"
    "  pushfd\n  pushad\n"
    "  push esi\n  push DWORD PTR [esp+48]\n"
    "  push DWORD PTR [esp+48]\n  push DWORD PTR [esp+48]\n"
    "  call _wd_read\n  add esp, 16\n  popad\n  popfd\n  ret 8\n"
    ".att_syntax prefix\n");

static void wd_stop(void) {
    unsigned i;
    if (!wd_apply) return;
    for (i = 0; i < sizeof wd_sites / sizeof wd_sites[0]; ++i) {
        DWORD site = (DWORD)g_orig + wd_sites[i];
        if (ch_active && wd_sites[i] == 0x9616) continue;
        if (wd_target(site) == (DWORD)wd_probe && !tx_write(site, 0xe8, (void*)wd_apply, 5))
            LOG("world filter restore failed site=%X\r\n", wd_sites[i]);
    }
}

static void wd_start(void) {
    DWORD base = (DWORD)g_orig;
    unsigned i;
    wd_batch = wd_open = wd_samples = wd_skipped = wd_count = wd_dropped = wd_ready = 0;
    memset(wd_add, 0, sizeof wd_add);
    if (!base || (DWORD)g_fn[IDX_EndFrame] != base + 0x3ba0 ||
        (DWORD)g_fn[IDX_RenderStateSet] != base + 0x42a0 ||
        fp_gv(base + 0xc5a0) != 0x0824448b) goto unknown;
    wd_apply = base + 0xc5a0;
    /* Validate the complete set before changing any call. */
    for (i = 0; i < sizeof wd_sites / sizeof wd_sites[0]; ++i) {
        DWORD target = wd_target(base + wd_sites[i]);
        if (target != wd_apply && target != (DWORD)wd_probe) goto unknown;
    }
    for (i = 0; i < sizeof wd_sites / sizeof wd_sites[0]; ++i) {
        DWORD site = base + wd_sites[i], target = wd_target(site);
        if (target == (DWORD)wd_probe) continue;
        if (target != wd_apply || !tx_write(site, 0xe8, wd_probe, 5)) {
            wd_stop();
            goto unknown;
        }
    }
    wd_ready = 1;
    return;
unknown:
    LOG("world filter capture=%d probe unavailable, renderer or call site mismatch\r\n", g_marker);
}
