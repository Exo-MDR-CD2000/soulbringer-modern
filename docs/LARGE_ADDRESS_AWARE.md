# Notes: giving the game 4 GB of address space (large-address-aware)

Written 2026-12-01. Status: **write-up only. Not planned, nothing changed, nothing tested.** The user's decision (2026-12-01): document how it would be done; the HD texture work ([`TEXTURE_LOADER_PLAN.md`](TEXTURE_LOADER_PLAN.md)) stays within the game's 2 GB and builds on what the Nexus texture mod has proven. This file is for the day memory becomes the limit.

---

## 1. Short answer

- The game is a **32-bit program that is not large-address-aware**, so Windows gives it **2 GB** of address space, shared by the game, its DLLs, the renderer's texture surfaces and anything Soulbringer Modern loads.
- **One bit in the exe's header** (`IMAGE_FILE_LARGE_ADDRESS_AWARE`) raises that to **4 GB on 64-bit Windows** (3 GB at most on 32-bit Windows, and only with a boot option).
- That bit is read by Windows **when the process starts**, so it must be in **the exe file**: the proxy DLL loads too late to set it, and nothing else can set it from outside.
- The risk is old code that assumes addresses stay below 2 GB. It would need a test that **forces** high addresses (section 5), not just a normal play session.

---

## 2. The facts (checked 2026-12-01, read only)

`SoulbringeVCnoeax.exe` (SHA-256 `4816ee96…c5c304`, 3,293,184 bytes, the supported build in README.md):

| Field | File offset | Value |
|---|---|---|
| PE header | `0xF8` | |
| COFF `Characteristics` | `0x10E` (2 bytes) | `0x010F` = relocations stripped, executable, no line numbers, no local symbols, 32-bit machine. **Bit `0x0020` (large-address-aware) clear** |
| Optional header `CheckSum` | `0x150` | `0` (not used: Windows only checks it for drivers and some system files, so no checksum to fix) |
| `ImageBase` | | `0x400000` |
| Stack / heap reserve | | 1 MB / 1 MB |

With the bit set, `Characteristics` becomes **`0x012F`** and the file's SHA-256 becomes **`1c81dc33425738d0e6928d8202816506412dc036d7e9e433292176c6d3319d19`** (computed in memory from the user's copy; that is the only change).

Address space by case (a 32-bit process):

| Windows | Bit clear | Bit set |
|---|---|---|
| 64-bit (Windows 10/11, the user's PC) | 2 GB | **4 GB** |
| 32-bit | 2 GB | 3 GB only with the boot option `increaseuserva`, else 2 GB |

Code that runs inside the game process and would see addresses above 2 GB:

| Module | From | Era |
|---|---|---|
| `SoulbringeVCnoeax.exe` | the game | 2000 |
| `data\ai.dll`, `data\base.dll`, `data\pentium.dll` / `katmai.dll` / `3DNow.dll` (CPU-specific maths), `data\bink32.dll`, `data\AviPlay*.dll`, `BINKW32.DLL` | the game | 2000 |
| `D3d7Lib_orig.dll` | the game's renderer | 2000 |
| `patch.dll` | GOG's compatibility patch | 2012 |
| `ddraw.dll` (DDrawCompat), `dsound.dll` + `dsoal-aldrv.dll` (DSOAL / OpenAL Soft) | bundled | current, built with modern compilers |
| `D3d7Lib.dll` | Soulbringer Modern | ours |

The modern modules are not a worry. The 2000-era ones are the risk (section 4).

---

## 3. How it would be done

### 3.1 Why it can't be done from the proxy

Windows decides the size of the address space when it creates the process, from the exe's header. By the time the game loads `D3d7Lib.dll`, that decision is made. There is also no compatibility shim for it, and the GOG launcher (`Soulbringer.exe`) starts `SoulbringeVCnoeax.exe` by its fixed name, so a renamed patched copy would not be started either. The exe file itself has to carry the bit.

### 3.2 The change

Set bit `0x0020` of the 2 bytes at file offset `0x10E`: `0F 01` becomes `2F 01`. Nothing else changes. Microsoft's own tool does the same (`editbin /LARGEADDRESSAWARE`), as do the community "4GB patch" tools.

### 3.3 In the installer (sketch, not built)

Same pattern as the renderer DLL, which `install.bat` already replaces while keeping the original:

1. Only if the exe's SHA-256 is the supported one (`4816ee96…`). An already-patched exe (`1c81dc33…`) counts as done; anything else is left alone with a message.
2. Back up the exe into `SoulbringerModern\backup\SoulbringeVCnoeax.exe` (not next to the exe, so the launcher and the player never pick the wrong one), with a marker file `SoulbringerModern\laa.installed`.
3. Set the bit, then check the new SHA-256 is `1c81dc33…`; if not, restore the backup.
4. Batch files cannot edit bytes, so the edit runs through PowerShell from `install.bat` (Windows 10 has it): read all bytes, change the one byte, write them back. A few lines; no new executable shipped.
5. Opt-in or opt-out like the other parts: `install.bat laa` (opt-in) is the safer start, since it changes a game file.
6. `uninstall.bat`: with the marker, put the backup back (after checking the current exe is the patched one; if the player changed it since, leave it and say so).

Things to tell the player in the README:
- **Steam "Verify integrity of game files" and GOG Galaxy's repair undo it** (the exe no longer matches). Running `install.bat` again redoes it.
- The launcher's EAX option starts the other exe (`SoulbringeVC.exe`), which would not be patched. It can't run on modern Windows anyway (README "Install").

### 3.4 What else changes in Soulbringer Modern

- The proxy checks code bytes before each patch, not the exe's file hash, so its patches are not affected.
- README's table of supported files would list the patched hash too.
- The debug log should say whether the bit is set (read the exe's header in memory: the loaded image's PE header at `0x400000`) and the largest free address block, so a report shows at once which case it was.
- Our own code must be checked for the same mistakes as old code (section 4): pointers held in `int`, signed comparisons of addresses, `%d` for pointers in the log (harmless but misleading). The proxy mostly uses `DWORD`/pointer types; a review would confirm.

---

## 4. The risk: code that assumes addresses below 2 GB

Programs are not marked large-address-aware by default because some code breaks when an address has its top bit set (≥ `0x80000000`):
- **signed comparisons** of pointers (`if (p < q)` compiled as a signed compare, or `if ((int)p < 0)` used as an error check);
- **the top bit used as a flag** inside a pointer value;
- pointer arithmetic in signed integers (`(int)p / 2`, differences overflowing);
- sizes or offsets computed from pointers into `int` and then checked for `< 0`.

Such bugs show only when an allocation actually lands above 2 GB. In normal play that happens late, when memory is already full, so a quick test would pass and a crash would come hours into a playthrough. There is no way to rule them out by reading the 2000-era code in full; they have to be provoked.

---

## 5. How it would be tested

### 5.1 Force high addresses

Two ways to make every allocation land above 2 GB from the start:

- **Windows' own switch**: registry `HKLM\SYSTEM\CurrentControlSet\Control\Session Manager\Memory Management`, `AllocationPreference` = `0x100000` (`MEM_TOP_DOWN`), then reboot. Every program on the PC then allocates from the top, so it is a test-machine setting only, and must be removed afterwards.
- **From the proxy (preferred)**: a `[Debug]` switch that, at the real renderer load, **reserves** every free region below `0x80000000` with `VirtualAlloc(MEM_RESERVE)` (reserved, not committed: no memory used), so everything the game, its DLLs and the renderer allocate afterwards gets an address above 2 GB. Released in `DllMain` detach; not done in the first (hardware-check) load. Logged: how much was reserved, the lowest address handed out afterwards. Limitation: what was allocated before the renderer loads (the exe, early DLLs, the start of the heaps) stays low, which is fine: the textures, levels and sounds loaded later are what matter.

### 5.2 Test session

With the forced high addresses and `Log=1`, one change at a time:
1. Start, main menu, options, new game: the opening cutscene (Bink video and in-engine), the jetty, the conversation with Allis.
2. Load a save, several area changes, inventory, journal, map, character screen, combat, a few conversations.
3. Alt-tab, a long idle (the game running ~30 min), quit to menu and load again.
4. EAX on (DSOAL) and the HD textures (once built) in the same session.
5. A crash or misbehaviour: the log and a minidump (Windows Error Reporting's `LocalDumps` key) give the failing module; then compare with the same steps without the forced reservation.

Exit check: the same session without crashes or visible differences, with the log showing allocations above 2 GB in use. Only then could it be offered, and opt-in first.

### 5.3 What it would gain

**Update (2026-12-01):** measured, uncompressed HD textures leave ~513 MB free during play (each enlarged slot ~4 MB with its video copy) and the compressed ones (`[Textures] Compress=1`, DXT1) ~900 MB (~0.5 MB per slot), against ~1,040 MB without HD textures (TEXTURE_LOADER_PLAN sections 6a/6b). With compression the 2 GB are not the limit for 4x textures, so this route is even less needed than when it was written.

Roughly 2 GB more for textures: e.g. full-colour (A8R8G8B8) HD surfaces for every enlarged slot (~436 MB at 1024²), a larger texture cache, or 2048² for selected textures (TEXTURE_LOADER_PLAN section 5). Measure first: the HD texture plan's phase 0 logs how close the game gets to 2 GB. If it stays well below, this is not needed.

---

## 6. Open questions

- Does any 2000-era module (game exe, `ai.dll`, Bink, the original renderer) misbehave with high addresses? Only the test in section 5 can tell.
- Does GOG's `patch.dll` check the exe (size, hash) before applying its fixes? It loaded with the unpatched exe in every session so far; with a changed header it is untested.
- Is the Steam exe byte-identical to GOG's (README says both ship the same build; not checked on a Steam install), and does Steam's launcher care about a changed exe beyond "verify integrity"?
- Would the player rather have it opt-in (`install.bat laa`) or on by default once tested?
