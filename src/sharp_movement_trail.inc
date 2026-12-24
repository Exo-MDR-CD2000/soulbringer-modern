static int mt_active, mt_failed;
static DWORD mt_count, mt_seen, mt_sharp, mt_restored, mt_errors;
static struct { DWORD batch, start, end; } mt_runs[256];
void __cdecl mt_mem(void);
void __cdecl mt_vb(void);
void __cdecl mt_vb2(void);

__asm__(
    ".intel_syntax noprefix\n.text\n"
    /* The replaced instructions pushed type and device, then called
       DrawPrimitive or DrawPrimitiveVB. ESI identifies the renderer batch.
       Leave our return address between type and the four original args. */
    ".globl _mt_mem\n_mt_mem:\n  push eax\n  push ecx\n  jmp 1f\n"
    ".globl _mt_vb\n_mt_vb:\n  push edx\n  push eax\n  jmp 1f\n"
    ".globl _mt_vb2\n_mt_vb2:\n  push ecx\n  push eax\n"
    "1:\n  push esi\n  call _mt_draw\n  add esp, 12\n  ret 16\n"
    ".att_syntax prefix\n");

/* The destination trail and unrelated sparkles share a texture and draw
   helper. Identify the progression of animation columns along a path.
   Keep copies of bounds only, never a pointer to unlocked vertex data. */
typedef struct { float x,y,w; } MtPoint;
typedef struct { DWORD batch,start,phase; MtPoint p; } MtQuad;
#define MT_MAX 256
static MtQuad mt_quad[MT_MAX];
static DWORD mt_n, mt_candidates, mt_overflow;

static float mt_abs(float x) { return x < 0 ? -x : x; }
static float mt_max(float a,float b) { return a > b ? a : b; }
static float mt_dist(MtPoint a,MtPoint b) {
    return mt_max(mt_abs(a.x-b.x),mt_abs(a.y-b.y));
}
static float mt_median(float* a, unsigned n) {
    unsigned i,j;
    for (i=1;i<n;++i) {
        float v=a[i];
        for (j=i;j && a[j-1]>v;--j) a[j]=a[j-1];
        a[j]=v;
    }
    return a[n/2];
}

/* A full path has 64 sprites spread over seven animation columns.
   The three atlas rows are interchangeable. Ignore sparse columns, distant
   outliers and crowded phases. Reject a ring or a path doubling back. */
static __attribute__((noinline)) void mt_classify(DWORD batch) {
    static float x[MT_MAX],y[MT_MAX],w[MT_MAX];
    MtPoint centers[7];
    DWORD i,j,mask=0,groups=0,keep=0;
    int last=-1, first=-1;
    float length=0;
    if (!mt_n || mt_overflow) return;
    for (j=0;j<7;++j) {
        unsigned n=0, nearCount=0;
        MtPoint c;
        for (i=0;i<mt_n;++i) {
            const MtQuad* q=&mt_quad[i];
            if (q->batch!=batch || q->phase!=j) continue;
            x[n]=q->p.x; y[n]=q->p.y; w[n++]=q->p.w;
        }
        if (n<6) continue;
        c.x=mt_median(x,n); c.y=mt_median(y,n); c.w=mt_median(w,n);
        for (i=0;i<mt_n;++i) {
            const MtQuad* q=&mt_quad[i];
            if (q->batch==batch && q->phase==j && mt_dist(q->p,c)<=1.25f*c.w) ++nearCount;
        }
        if (nearCount<6 || nearCount>10) continue;
        if (last>=0) {
            float d=mt_dist(c,centers[last]);
            if (j!=(DWORD)last+1 || d>3.6f*mt_max(c.w,centers[last].w)) goto discard;
            length+=d;
        } else first=(int)j;
        centers[j]=c;
        last=(int)j; mask|=1u<<j; ++groups;
    }
    if (groups>=4) {
        float span=mt_dist(centers[first],centers[last]);
        if (span<1.3f*mt_max(centers[first].w,centers[last].w) || span<0.68f*length) goto discard;
        for (i=0;i<mt_n;++i) {
            const MtQuad* q=&mt_quad[i];
            if (q->batch!=batch || !(mask & (1u<<q->phase))) continue;
            if (mt_dist(q->p,centers[q->phase])>1.25f*centers[q->phase].w) continue;
            ++mt_seen;
            if (mt_count && mt_runs[mt_count-1].batch==batch && mt_runs[mt_count-1].end==q->start) {
                mt_runs[mt_count-1].end+=6;
            } else if (mt_count<MT_MAX) {
                mt_runs[mt_count].batch=batch;
                mt_runs[mt_count].start=q->start;
                mt_runs[mt_count++].end=q->start+6;
            } else ++mt_errors;
        }
    }
discard:
    /* Consume even a rejected batch before the renderer can reuse it. */
    for (i=0;i<mt_n;++i) if (mt_quad[i].batch!=batch) mt_quad[keep++]=mt_quad[i];
    mt_n=keep;
}

static void mt_commit(const DWORD* frame) {
    const DWORD* a=frame+2;
    DWORD table,slot,batch,start,tail;
    int phase,row;
    Cap c;
    MtQuad* q;
    if (a[0]!=1 || a[1]!=0x59 || a[2]!=2 || wd_parent(frame,0x34,0x42c730)!=0x5d8619) return;
    /* 42C76B stores the first vertex, then advances five 32-byte vertices
       before 42CB02. Read the finished quad while it is still locked. */
    tail=fp_gv(0x34fa314);
    if (tail<160 || !readable((void*)(tail-160),192)) return;
    cap_bounds(&c,(const float*)(tail-160),6);
    if (!(c.minw>=0 && c.maxw<0.1f && c.maxx>c.minx && c.maxy>c.miny &&
          c.minu>=0 && c.maxu<0.44f && c.minv>=0.249f && c.maxv<0.44f)) return;
    phase=(int)(c.minu*16+0.5f); row=(int)(c.minv*16+0.5f);
    if (phase>6 || row<4 || row>6 ||
        mt_abs(c.minu-phase/16.0f)>0.001f || mt_abs(c.minv-row/16.0f)>0.001f ||
        mt_abs(c.maxu-c.minu-15/256.0f)>0.001f || mt_abs(c.maxv-c.minv-15/256.0f)>0.001f) return;
    ++mt_candidates;
    table=fp_gv((DWORD)g_orig+0x786c0);
    if (!table) return;
    slot=fp_gv(table+0x950+0x140+4*0x59);
    batch=slot ? fp_gv(slot+0xe8) : 0;
    if (!readable((void*)batch,0x4c) || fp_gv(batch+0x30)!=4) return;
    start=fp_gv(batch+0x48);
    if (start>0x100000 || start%3) return;
    if (mt_n>=MT_MAX) { mt_overflow=1; ++mt_errors; return; }
    q=&mt_quad[mt_n++];
    q->batch=batch; q->start=start; q->phase=(DWORD)phase;
    q->p.x=(c.minx+c.maxx)*0.5f; q->p.y=(c.miny+c.maxy)*0.5f; q->p.w=c.maxx-c.minx;
}

typedef long (WINAPI *MtDraw)(void*,DWORD,DWORD,DWORD,DWORD,DWORD);
typedef long (WINAPI *MtGet)(void*,DWORD,DWORD,DWORD*);
typedef long (WINAPI *MtSet)(void*,DWORD,DWORD,DWORD);
long __cdecl mt_draw(DWORD batch, void* dev, DWORD type, DWORD ret,
                     DWORD data, DWORD first, DWORD count, DWORD flags) {
    DWORD site = ret-(DWORD)g_orig, i, keep = 0, pos = 0, old = 0;
    int mem = site == 0xa047 || site == 0xa0cc || site == 0xa140;
    int again = site == 0xa047 || site == 0x9f3c;
    DWORD step = mem ? 32 : 1;
    void** vt = *(void***)dev;
    MtDraw draw = (MtDraw)vt[mem ? 25 : 31];
    MtGet get = (MtGet)vt[36];
    MtSet set = (MtSet)vt[37];
    long hr = 0;
    if (mt_n && GetCurrentThreadId() == g_mainThread) mt_classify(batch);
    if (!mt_count || GetCurrentThreadId() != g_mainThread)
        return draw(dev,type,data,first,count,flags);
    for (i = 0; i < mt_count; ++i) {
        DWORD start = mt_runs[i].start, end = mt_runs[i].end;
        if (mt_runs[i].batch != batch || again) {
            if (keep != i) mt_runs[keep] = mt_runs[i];
            ++keep;
        }
        if (mt_runs[i].batch != batch || mt_failed || type != 4 ||
            start < pos || end > count || count % 3 || !get || !set) continue;
        if (get(dev,0,16,&old) < 0 || old != 2) { ++mt_errors; continue; }
        if (start > pos) {
            hr = draw(dev,type,data,first+pos*step,start-pos,flags);
            pos = start;
        }
        if (set(dev,0,16,1) < 0) { ++mt_errors; continue; }
        hr = draw(dev,type,data,first+start*step,end-start,flags);
        pos = end;
        if (hr >= 0) mt_sharp += (end-start)/6;
        else ++mt_errors;
        if (set(dev,0,16,old) < 0 && set(dev,0,16,old) < 0) {
            ++mt_errors;
            mt_failed = 1;
        } else ++mt_restored;
    }
    mt_count = keep;
    if (!pos || pos < count) hr = draw(dev,type,data,first+pos*step,count-pos,flags);
    return hr;
}

static const struct { DWORD rva; void (*fn)(void); unsigned char bytes[5]; } mt_sites[] = {
    { 0xa13b, mt_mem, {0x50,0x51,0xff,0x52,0x64} },
    { 0xa042, mt_mem, {0x50,0x51,0xff,0x52,0x64} },
    { 0xa0c7, mt_mem, {0x50,0x51,0xff,0x52,0x64} },
    { 0xa431, mt_vb,  {0x52,0x50,0xff,0x51,0x7c} },
    { 0x9fbc, mt_vb,  {0x52,0x50,0xff,0x51,0x7c} },
    { 0x9f37, mt_vb2, {0x51,0x50,0xff,0x52,0x7c} }
};
#define MT_SITES (sizeof mt_sites / sizeof mt_sites[0])
static int mt_equal(DWORD addr, const unsigned char* bytes, unsigned n) {
    const unsigned char* p = (const unsigned char*)addr;
    unsigned i;
    if (!readable(p,n)) return 0;
    for (i=0; i<n; ++i) if (p[i]!=bytes[i]) return 0;
    return 1;
}
static void mt_stop(void) {
    unsigned i;
    if (!mt_active) return;
    for (i=0; i<MT_SITES; ++i) {
        DWORD site = (DWORD)g_orig + mt_sites[i].rva;
        if (wd_target(site) == (DWORD)mt_sites[i].fn) tx_restore(site,mt_sites[i].bytes,5);
    }
    mt_active = 0;
    mt_count = 0;
}
static void mt_scene(void) {
    unsigned i;
    DWORD base = (DWORD)g_orig;
    mt_candidates = mt_n = mt_overflow = 0;
    mt_count = mt_seen = mt_sharp = mt_restored = mt_errors = 0;
    if (g_cfgStock || !g_cfgSharpMovementTrail || mt_failed) { mt_stop(); return; }
    if (mt_active) return;
    if (!base || (DWORD)g_fn[IDX_CommitTri] != base+0x5830 ||
        fp_gv(base+0x5886) != 0x00e8808b ||
        fp_gv(0x42c76c) != 0x34fa314 || wd_target(0x5d8614) != 0x42c730) goto fail;
    for (i=0; i<MT_SITES; ++i)
        if (!mt_equal(base+mt_sites[i].rva,mt_sites[i].bytes,5)) goto fail;
    mt_active = 1;
    for (i=0; i<MT_SITES; ++i)
        if (!tx_write(base+mt_sites[i].rva,0xe8,mt_sites[i].fn,5)) goto fail;
    return;
fail:
    mt_stop();
    mt_failed = 1;
    if (g_cfgLog) LOG("movement trail: unsupported game or renderer, skipping\r\n");
}
