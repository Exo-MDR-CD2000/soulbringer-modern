/* Offline test of renderlog's argument checks (tools/renderlog/build.sh builds it).
 *
 * Built twice from this file:
 *   -DFAKE  -> fake_renderer.dll: a stand-in renderer with StartScene, EndScene, CreateTexture,
 *             DestroyAllTextures, AddTri, CommitTri (AddTri returns a static buffer, or 0 for 7 triangles)
 *   (none)  -> test_checks.exe: loads the logger as D3d7Lib.dll (RenderLog.ini [D3d7Lib]
 *             Target=fake_renderer.dll) and makes one good and several bad calls; the build
 *             script then compares the log's "argument checks" totals with the expected ones.
 * No C runtime. */
typedef unsigned int DWORD; typedef void* HMODULE; typedef void* FARPROC;
#define WINAPI __stdcall

#ifdef FAKE
static float g_buf[3 * 64 * 8];
__declspec(dllexport) int  __cdecl StartScene(void) { return 0; }
__declspec(dllexport) int  __cdecl EndScene(void) { return 0; }
__declspec(dllexport) int  __cdecl CreateTexture(int slot, void* desc) { (void)slot; (void)desc; return 0; }
__declspec(dllexport) int  __cdecl DestroyAllTextures(void) { return 0; }
__declspec(dllexport) void* __cdecl AddTri(int bucket, int mat, int n) { (void)bucket; (void)mat; return n == 7 ? 0 : (void*)g_buf; }
__declspec(dllexport) int  __cdecl CommitTri(int bucket, int mat, int n) { (void)bucket; (void)mat; (void)n; return 0; }
int WINAPI DllMain(HMODULE h, DWORD r, void* p) { (void)h; (void)r; (void)p; return 1; }
#else
__declspec(dllimport) HMODULE WINAPI LoadLibraryA(const char*);
__declspec(dllimport) int     WINAPI FreeLibrary(HMODULE);
__declspec(dllimport) FARPROC WINAPI GetProcAddress(HMODULE, const char*);
__declspec(dllimport) void    WINAPI ExitProcess(DWORD);

typedef int   (__cdecl *F0)(void);
typedef int   (__cdecl *FC)(int, void*);
typedef void* (__cdecl *FA)(int, int, int);
typedef int   (__cdecl *FM)(int, int, int);

void start(void) {
    HMODULE h = LoadLibraryA("D3d7Lib.dll");
    F0 ss, es; FC ct; FA add; FM com;
    if (!h) ExitProcess(2);
    ss = (F0)GetProcAddress(h, "StartScene"); es = (F0)GetProcAddress(h, "EndScene");
    ct = (FC)GetProcAddress(h, "CreateTexture"); add = (FA)GetProcAddress(h, "AddTri"); com = (FM)GetProcAddress(h, "CommitTri");
    if (!ss || !es || !ct || !add || !com) ExitProcess(3);
    add(0, 5, 1);                 /* outside the scene, material 5 not created yet: scene + uncreated */
    ss();
    ct(5, 0);
    add(0, 5, 2); com(0, 5, 2);   /* good */
    add(0, 5, 2); com(0, 5, 3);   /* commit more than added */
    add(0, 0x150, 1);             /* material out of range (and never created) */
    add(20, 5, 1);                /* bucket out of range */
    add(0, 5, -1);                /* negative count */
    add(0, 5, 7);                 /* the fake returns 0: vertex pointer not writable */
    es();
    FreeLibrary(h);
    ExitProcess(0);
}
#endif
