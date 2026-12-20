/* A stand-in renderer for tests/launcher/smoke.sh: built as Sft8Lib.dll / D3d6Lib.dll / D3d7Lib.dll.
   Its Detect checks the list as the game's DetectAll prepares it (LAUNCHER_PLAN section 4, route A:
   { records, count }, 20 records of 0xB4 bytes, +0x3C = -1, +0x9C = -1, +0xA0 = 0xFF, +0xAC = a mode
   table) and appends STUB_ADD records; a wrong list makes the count 1000, which the test sees as the
   launcher's exit code. */
typedef struct { unsigned char *rec; int count; } List;
__declspec(dllexport) void __cdecl Detect(List *l) {
    int i;
    for (i = 0; i < 20; i++) {
        unsigned char *r = l->rec + i * 0xB4;
        if (*(int*)(r + 0x3C) != -1 || *(int*)(r + 0x9C) != -1 || r[0xA0] != 0xFF || !*(void**)(r + 0xAC)) { l->count = 1000; return; }
    }
    if (l->count < 0 || l->count > 17) { l->count = 1000; return; }
    l->count += STUB_ADD;
}
int __stdcall _DllMainCRTStartup(void *h, unsigned r, void *p) { (void)h; (void)r; (void)p; return 1; }
