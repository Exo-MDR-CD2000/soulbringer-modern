/* Smoke test for the renderer logging proxy (tools/renderlog/build.sh test):
 * loads <dir>\D3d6Lib.dll (the logger, with the original renderer next to it as D3d6Lib_orig.dll),
 * calls GetDllDescription(buffer) and FlipScene(1)-free functions only, faults once on purpose
 * (the logger's exception recorder must log it; this test's own handler then skips the
 * instruction), and unloads (the logger writes its totals). Checks are done on the log by
 * the build script. No C runtime. */
typedef unsigned int DWORD; typedef void* HMODULE; typedef void* FARPROC;
#define WINAPI __stdcall
__declspec(dllimport) HMODULE WINAPI LoadLibraryA(const char*);
__declspec(dllimport) int     WINAPI FreeLibrary(HMODULE);
__declspec(dllimport) FARPROC WINAPI GetProcAddress(HMODULE, const char*);
__declspec(dllimport) void*   WINAPI AddVectoredExceptionHandler(DWORD, void*);
__declspec(dllimport) void    WINAPI ExitProcess(DWORD);

static long WINAPI skip(void** e) {                 /* EXCEPTION_POINTERS: [0] record, [1] context */
    DWORD* rec = (DWORD*)e[0]; unsigned char* ctx = (unsigned char*)e[1];
    if (rec[0] != 0xC0000005) return 0;
    *(DWORD*)(ctx + 0xB8) += 5;                     /* Eip past "mov eax, [0]" (A1 00 00 00 00) */
    return -1;                                      /* EXCEPTION_CONTINUE_EXECUTION */
}

void start(void) {
    char desc[1024];
    HMODULE h;
    int (__cdecl *gdd)(char*);
    AddVectoredExceptionHandler(0, (void*)skip);    /* after the logger's (it asks to be first) */
    h = LoadLibraryA("D3d6Lib.dll");
    if (!h) ExitProcess(2);
    gdd = (int (__cdecl*)(char*))GetProcAddress(h, "GetDllDescription");
    if (!gdd) ExitProcess(3);
    gdd(desc);
    gdd(desc);
    __asm__ volatile(".byte 0xA1, 0, 0, 0, 0" ::: "eax", "memory");   /* mov eax, [0]: one access violation */
    FreeLibrary(h);
    ExitProcess(0);
}
