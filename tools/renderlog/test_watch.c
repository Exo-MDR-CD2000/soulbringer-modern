/* Offline test of renderlog's AI node-table watch (tools/renderlog/build.sh test).
 * This exe plays ai.dll: it holds a path-finding object (table +0x4C, used +0x54, count +0x74)
 * and a pointer to it, and tells the logger where (RenderLog.ini AiModule = this exe,
 * AiObjectRva, AiSignature=0, WatchIndex=3, Target=fake_renderer.dll). Then:
 *   StartScene           -> the logger checks the table and sets the debug registers
 *   table[3] = 0x80      -> a hardware watchpoint hit with a bad value: "WATCH: BAD VALUE"
 *   table[5] = a node    -> a good write: listed as a writer
 *   StartScene again     -> the table check reports entry 3 ("AI TABLE")
 *   FreeLibrary, then table[3] written again: must not fault (the registers were cleared)
 * The build script checks the log. No C runtime. */
typedef unsigned int DWORD; typedef void* HMODULE; typedef void* FARPROC;
#define WINAPI __stdcall
__declspec(dllimport) HMODULE WINAPI LoadLibraryA(const char*);
__declspec(dllimport) int     WINAPI FreeLibrary(HMODULE);
__declspec(dllimport) FARPROC WINAPI GetProcAddress(HMODULE, const char*);
__declspec(dllimport) HMODULE WINAPI GetModuleHandleA(const char*);
__declspec(dllimport) int     WINAPI WritePrivateProfileStringA(const char*, const char*, const char*, const char*);
__declspec(dllimport) void    WINAPI ExitProcess(DWORD);

static unsigned char g_obj[0x94];
static volatile DWORD g_table[3000];
static unsigned char g_nodes[8][0x30];
static DWORD g_objptr;

static void hex(char* o, DWORD v) {
    static const char d[] = "0123456789ABCDEF"; int i;
    o[0] = '0'; o[1] = 'x';
    for (i = 0; i < 8; i++) o[2 + i] = d[(v >> (28 - 4 * i)) & 15];
    o[10] = 0;
}

typedef int (__cdecl *F0)(void);

void start(void) {
    HMODULE h; F0 ss, es; char rva[12]; int i;
    for (i = 0; i < 5; i++) g_table[i] = (DWORD)g_nodes[i];
    *(DWORD*)(g_obj + 0x4C) = (DWORD)g_table;
    *(DWORD*)(g_obj + 0x54) = 5;
    *(DWORD*)(g_obj + 0x74) = 5;
    g_objptr = (DWORD)g_obj;
    hex(rva, (DWORD)&g_objptr - (DWORD)GetModuleHandleA(0));
    WritePrivateProfileStringA("D3d7Lib", "Target", "fake_renderer.dll", ".\\RenderLog.ini");
    WritePrivateProfileStringA("D3d7Lib", "AiModule", "test_watch.exe", ".\\RenderLog.ini");
    WritePrivateProfileStringA("D3d7Lib", "AiObjectRva", rva, ".\\RenderLog.ini");
    WritePrivateProfileStringA("D3d7Lib", "AiSignature", "0", ".\\RenderLog.ini");
    WritePrivateProfileStringA("D3d7Lib", "WatchIndex", "3", ".\\RenderLog.ini");
    h = LoadLibraryA("D3d7Lib.dll");
    if (!h) ExitProcess(2);
    ss = (F0)GetProcAddress(h, "StartScene"); es = (F0)GetProcAddress(h, "EndScene");
    if (!ss || !es) ExitProcess(3);
    ss();
    g_table[3] = 0x80;                     /* bad value into the fixed watch index */
    g_table[5] = (DWORD)g_nodes[5];        /* a good write into slot "used" */
    es();
    ss();                                  /* the table check finds entry 3 */
    es();
    FreeLibrary(h);
    g_table[3] = 0x81;                     /* after unload: no watchpoint may fire any more */
    ExitProcess(0);
}
