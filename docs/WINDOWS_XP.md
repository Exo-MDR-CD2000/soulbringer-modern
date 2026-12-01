# Notes: could Soulbringer Modern run on Windows XP?

Written 2026-12-01. Status: **analysis only. Nothing changed, nothing tested on XP.** The user wants to revisit this claim later; this file holds what was checked, what is only reasoned, and what it would take to turn "should work" into "supported".

Question (user): GOG lists Windows XP as the game's minimum OS. Could the mod work down to XP?

---

## 1. Short answer

- **Soulbringer Modern's own DLL** (`D3d7Lib.dll`) uses nothing that XP lacks, but **as built it declares Windows Vista (6.0) as its minimum**, which XP's loader very likely refuses. One linker option would change that.
- **The two bundled tools cannot run on XP**: DDrawCompat v0.7.2 and DSOAL r699 / OpenAL Soft r11050 declare Vista and import Vista-only functions.
- **XP does not need them**: DDrawCompat fixes DirectDraw problems that started with Vista, and DSOAL replaces the hardware EAX that Vista removed; on XP, DirectDraw works as the game expects and EAX works through a Creative card's drivers.
- So on XP the mod would be installed **without** the bundled tools (`install.bat noddraw noeax`). Until someone tests it on XP, the honest wording is **"should work, untested"**.

---

## 2. What was checked (2026-12-01)

Each DLL's PE header (the "OS version" and "subsystem version" fields: the minimum Windows a program says it needs) and its import table, read with a small script (`struct` over the PE headers; the list of post-XP functions it looks for is a sample of the common Vista additions: SRW locks, condition variables, `Fls*`, `*Ex` locale functions, `InitOnce*`, `GetFileInformationByHandleEx`, `AvSetMmThreadCharacteristics`, `SHGetKnownFolderPath`, `PropVariantClear` …).

| File | OS / subsystem version | Imports | Vista-only functions found |
|---|---|---|---|
| `SoulbringeVCnoeax.exe` (the game) | 4.0 / 4.0 (Windows 95 / NT 4) | | none |
| `D3d7Lib_orig.dll` (the game's renderer) | 4.0 / 4.0 | | none |
| `patch.dll` (GOG's 2012 patch) | 5.0 / 5.0 (Windows 2000) | | none |
| **`D3d7Lib.dll` (Soulbringer Modern)** | **6.0 / 6.0** | `KERNEL32`, `USER32` | **none** |
| `ddraw.dll` (DDrawCompat v0.7.2) | 6.0 / 6.0 | `AVRT`, `bcrypt`, `dwmapi`, `IMM32`, `MSIMG32`, `UxTheme`, `VERSION`, `WindowsCodecs`, `WINMM`, `KERNEL32`, `USER32`, `GDI32`, `ADVAPI32`, `ole32` | `GetLocaleInfoEx`, `InitializeCriticalSectionEx`, `CompareStringEx`, `LCMapStringEx`, `Fls*`, `SleepConditionVariableSRW`, `WakeAllConditionVariable`, `AcquireSRWLock*` … |
| `dsound.dll` (DSOAL r699) | 6.0 / 6.0 | `KERNEL32`, `ole32`, `MSVCP140`, `VCRUNTIME140`, `api-ms-win-crt-*` | `GetLocaleInfoEx`, `SleepConditionVariableSRW`, `PropVariantClear` |
| `dsoal-aldrv.dll` (OpenAL Soft r11050) | 6.0 / 6.0 | `AVRT`, `WINMM`, `KERNEL32`, `USER32`, `SHELL32`, `ole32`, `MSVCP140`, `MSVCP140_ATOMIC_WAIT`, `VCRUNTIME140`, `api-ms-win-crt-*` | `AvSetMmThreadCharacteristicsW`, `AvRevertMmThreadCharacteristics`, SRW locks, condition variables, `GetFileInformationByHandleEx`, `GetLocaleInfoEx`, `InitOnceBeginInitialize`, `SHGetKnownFolderPath`, `PropVariantClear` |

`dwmapi.dll`, `bcrypt.dll` and `avrt.dll` do not exist on XP at all, and the Visual C++ 2015+ runtime (`VCRUNTIME140`, `api-ms-win-crt-*`) was only ever built for XP in its early versions (toolset `v140_xp`/`v141_xp`); these DLLs are built with current Visual Studio, which cannot target XP.

### Soulbringer Modern's imports in detail

- `src/imports/kernel32.def`: `LoadLibraryA`, `GetProcAddress`, `GetModuleFileNameA`, `GetModuleHandleA`, `CreateFileA`, `WriteFile`, `ReadFile`, `FlushFileBuffers`, `CloseHandle`, `GetTickCount`, `GetCurrentThreadId`, `IsBadReadPtr`, `ExitProcess`, `VirtualProtect`, `FlushInstructionCache`, `GetCurrentProcess`, `GetPrivateProfileIntA`, `GetCurrentProcessId`, `GetLocalTime`, `GetPrivateProfileStringA`, `VirtualAlloc`, `SetFilePointer`: all in Windows 95/NT 4 or 2000.
- `src/imports/user32.def`: `GetAsyncKeyState`, `MessageBoxA`, `wsprintfA`, `GetCursorPos`: all ancient.
- Loaded at run time with `GetProcAddress` from `gdi32.dll` (font redraw, EAX message, screenshots): `AddFontResourceExA`, `RemoveFontResourceExA` (Windows 2000), `CreateFontA`, `CreateCompatibleDC`, `SelectObject`, `DeleteObject`, `DeleteDC`, `GetGlyphOutlineA`, `GetTextFaceA`, `GetGlyphIndicesA` (Windows 2000, optional: the code copes without it), plus the screenshot code's GDI calls (`BitBlt` and friends).
- No C runtime (`-ffreestanding`, `/nodefaultlib`), so no `VCRUNTIME` dependency.
- CPU: `-march=i686 -mno-sse -mno-mmx`: runs on a Pentium Pro or later, so any XP machine.
- `/dynamicbase` (ASLR flag) and `/safeseh:no` are ignored by or valid on XP.

### Why the header matters

Windows reads the minimum version from the PE optional header (`MajorOperatingSystemVersion` / `MajorSubsystemVersion`). XP (5.1) refuses executables that declare 6.0 ("not a valid Win32 application"); for a DLL loaded with `LoadLibrary`, which is how the game loads its renderer, XP's loader very likely refuses it as well (`ERROR_BAD_EXE_FORMAT`). **Not verified on XP**: it is the first thing a test would show. The 6.0 comes from `lld-link`'s default for `/subsystem:windows`; nothing in the code asks for it.

---

## 3. What is only reasoned (not checked)

- **The mod's features on XP.** Everything the mod draws goes through the game's own renderer (`D3d7Lib_orig.dll`, Direct3D 7, part of the DirectX 9.0c runtime on XP): the widescreen patch, the 4:3 menus, the HUD layout, the text hook, the redrawn fonts, the EAX message. Nothing there depends on Windows itself, so it should behave as on Windows 10.
- **Graphics cards.** The redrawn fonts create four 1024 × 1024 A8R8G8B8 textures (and the EAX message one more). Most cards from the mid-2000s on support that; very old ones may not. The code already checks the surface the renderer created and leaves the font pages alone if it is not 1024² A8R8G8B8 (`fpg_write_pixels`), so the expected failure is "the game's original letters", not a crash. Untested.
- **DirectInput** (HUD mouse mapping): patches two entries of the mouse device's vtable; DirectInput 7 on XP has the same interfaces. Should work.
- **EAX on XP**: the game's own EAX 2.0 code (DEVLOG 2026-11-28, "EAX mapped") asks DirectSound for EAX 2.0 through `IKsPropertySet`. On XP with a Creative card (Sound Blaster Live!, Audigy, X-Fi) and its drivers, DirectSound itself answers yes: hardware EAX, as in 2000. Without such a card, no EAX (DSOAL cannot run on XP). The EAX message would then say nothing (no DSOAL) even when hardware EAX is on: `en_dsoal` looks for DSOAL specifically. To consider if XP becomes a target: a third message, "EAX 2.0 on (hardware)".
- **DDrawCompat on XP**: not needed. Its purpose is the Vista+ display model (DWM, composition); XP's DirectDraw is the one the game was written for. GOG's `patch.dll` was made for Windows 7/8 problems too; on XP it should be harmless.
- **The installer**: `install.bat` uses `setlocal EnableExtensions EnableDelayedExpansion`, `if /i`, `for %%A in (%*)`, `fc /b`, `copy /y`: all available in XP's `cmd.exe`.

---

## 4. What it would take

1. **Build**: link with `-subsystem:windows,5.01` (in `build.sh` and `build.cmd`; `5.01` is XP 32-bit). It changes only the header field; Windows 10/11 load the DLL the same. Check afterwards with the header script of section 2 (expect 5.1 / 5.1).
2. **Installer**: detect XP and skip the bundled tools there automatically, e.g. from `ver` (XP prints `Microsoft Windows XP [Version 5.1.2600]`), with a message; keep `noddraw` / `noeax` for manual control.
3. **EAX message**: optionally recognise hardware EAX (EAX on, no DSOAL) and say "EAX 2.0 on (hardware)".
4. **Test on XP** (section 5), then update the README's requirements.

Effort: steps 1-3 are small (an hour or two with tests); step 4 needs an XP machine.

---

## 5. How to test it

**Machine**: preferably real hardware (any PC with XP SP3 and a DirectX 9 card). A virtual machine (VirtualBox, VMware) runs XP, but its 3D acceleration for old Direct3D is limited, so a failure there may be the VM, not the mod; a success is meaningful.

**Setup**: XP SP3 with DirectX 9.0c (end-user runtime), the GOG offline installer of Soulbringer, the release zip built with step 1, installed with `install.bat noddraw noeax`.

**Checklist** (with `[Debug] Log=1`, F11 on each):
1. The game starts with the mod (log `SoulbringerModern_…log` appears; first line names the version). If the renderer is refused, the game reports a missing or bad renderer or does not start: the header (step 1) is the suspect.
2. Main menu at 4:3 with bars; text enlarged; sharp fonts (log: `font pages: on … 1024x1024 A8R8G8B8`; if not, the card's texture limits).
3. Gameplay: widescreen world, HUD layout, HUD clicks, tooltips.
4. A conversation (portraits), the inventory, the map description (no space lines).
5. Alt-tab out and back.
6. With a Creative card: EAX (log `eax: on, version 2.0; DirectSound: …\system32\dsound.dll (not DSOAL…)`), and listening.

Record the results in DEVLOG and update this file's status line.

---

## 5b. DSOAL's minimum Windows, and its runtime (added 2026-12-01)

**DDrawCompat** is officially supported from Windows Vista (user). **DSOAL** states no minimum: neither its README, nor OpenAL Soft's README or ChangeLog (`third_party/dsoal/Documentation/`), nor their `CMakeLists.txt` (commits `7ce0fbd4` / `650d5b81`) names a Windows version or sets `_WIN32_WINNT`; both are C++20 projects built with current Visual Studio. The binaries set the real limit:
- Vista-only functions (section 2): **Vista at least**;
- the **Visual C++ 2015-2022 runtime**, 32-bit: `MSVCP140.dll`, `VCRUNTIME140.dll`, `MSVCP140_ATOMIC_WAIT.dll` (added in the 2019 versions of the runtime), and the Universal CRT (`api-ms-win-crt-*`, part of Windows 10/11, an update on 7/8.1). Microsoft's current installer for that runtime supports Windows 7 SP1 and later (from knowledge, not looked up). **Practical minimum: Windows 7 SP1.**

**Important beyond XP: the runtime is not shipped.** The game imports `DSOUND.DLL` statically, so if the bundled `dsound.dll` (DSOAL) cannot load because the 32-bit runtime is missing, the **game itself does not start** ("MSVCP140.dll was not found"). On the user's PC the runtime is installed (`SysWOW64\msvcp140.dll` 14.51.36247.0, `msvcp140_atomic_wait.dll` present), so it was never seen. **Decided (user, 2026-12-01): option 1, the runtime is not shipped; implemented.** Options considered:
1. `install.bat` checks for the 32-bit runtime (`%WINDIR%\SysWOW64\msvcp140.dll`, `vcruntime140.dll`, `msvcp140_atomic_wait.dll`; `System32` on 32-bit Windows) before installing DSOAL; if it is missing, DSOAL is skipped and the player is told to install `vc_redist.x86.exe` from Microsoft (the game runs, without EAX). Small, safe.
2. Ship the three runtime DLLs next to the game (Microsoft allows redistributing them with an application); on Windows 10/11 the Universal CRT is already there. More files, and they would need updating.
3. A DSOAL build without that runtime (DSOAL's CMake supports MinGW with static libstdc++), built by us in CI. Most work.

## 6. Open questions

- Does XP's loader refuse a DLL whose header says 6.0 when it is loaded with `LoadLibrary`? (Expected yes; step 1 removes the question.)
- Do older DSOAL / OpenAL Soft builds still run on XP (for EAX on XP without a Creative card)? Unknown; current builds do not.
- Does any DDrawCompat version help on XP at all? Probably irrelevant (XP does not have the problems it fixes).
- What does GOG's `patch.dll` do on XP? It declares Windows 2000 and imports nothing newer, so it loads; its behaviour there is untested.
