# GOG's `patch.dll`: what it does for Soulbringer

Reference note (2026-12-08, user's request). Collects what we have read and tested about GOG's 2012 compatibility layer, so far spread over `docs/DEVLOG.md` (2026-11-20, 2026-12-01 to 2026-12-04). Read-only findings from disassembly (`llvm-objdump`) and in-game tests; nothing here changes `patch.dll`. **Not complete:** items marked *unexplored* were only seen as strings or imports. ROADMAP 0.3 "Document what GOG's `patch.dll` already fixes".

## 1. How it is loaded

- GOG edited the import table of `SoulbringeVCnoeax.exe` to take `DirectDrawCreate`/`DirectDrawEnumerateA` from `PATCH.DLL` instead of `DDRAW.DLL`; the retail renderers (`D3d7Lib.dll`, `D3d6Lib.dll`) take `DirectDrawCreateEx`/`DirectDrawEnumerateExA` from it too. It is a static import of the exe, so its `DllMain` runs **before** our renderer proxy loads.
- It forwards DirectDraw to whatever `ddraw.dll` is in the game folder (DXWrapper's stub today, DDrawCompat earlier).
- `SoulbringeVC.exe` (the EAX exe) imports `DDRAW.DLL` directly and skips `patch.dll` (it also needs Creative's `EAX.DLL`, not shipped; DEVLOG 2026-11-30).
- UCyborg's retail (North American, 2000-04-27) exes and renderers name `patch.dll` nowhere, so with his set it is never loaded (DEVLOG 2026-12-03).
- Windows 11 Smart App Control may block it (unsigned; DEVLOG 2026-12-07, README Troubleshooting).

## 2. Settings

Read only (never written) from `%APPDATA%\GOG\SoulBringer\Config.ini`; when the file is absent (the usual case, also on the user's PC) every default applies. Key names are UTF-16 strings at `0x16380`-`0x165E8`.

| Section | Key | What it does | Default |
|---|---|---|---|
| `[Video]` | `ScaleMode` | its own picture scaling; selects whether the exe's video code gets an emulated DirectDraw object | *details unexplored* |
| `[Video]` | `Windowed`, `WindowWidth`, `WindowHeight` | windowed play through its DirectDraw layer | off |
| `[Video]` | `FrameLength` | frame limiter in its wrapped `Flip`, in ms; `0` = off; only while it wraps DirectDraw (section 6) | **16** (62.5 FPS) |
| `[Input]` | `WrapInput`, `ReverseMouse`, `ArrowCamera`, `MouseCamera`, `MouseMulti` | mouse/camera options | *unexplored* |
| `[Input]` | `BackgroundKeyboard`, `BackgroundMouse` | input while the game is not in front (presumably) | *unexplored* |
| `[Misc]` | `SkipIntro` | skips the intro videos (all or nothing) | off |
| `[Misc]` | `PassThrough` | `1` = never wrap DirectDraw (straight to `ddraw.dll`) | 0 |
| `[Misc]` | `SkipAiFix` | `0` = the six pathfinding hooks on, `>= 2` = off (section 3) | **0 (on)** |
| `[Misc]` | `SkipAiFix2` | `0` = the AI crash catcher on, `1` = on and beeps per catch, `2` = off (section 4) | **2 (off)** |

## 3. Pathfinding hooks in `ai.dll` (`SkipAiFix`)

- Installed in its `DllMain` (`0x100023E0` -> `0x10001200`, setting at `0x1001BFF0`): `LoadLibraryA("data\ai.dll")`, then `E9 rel32` jumps (written by `0x10005BD0`) at `ai.dll` + `0x32B09`, `0x32B0F`, `0x33332`, `0x37F80`, `0x173D7`, `0x3292C` to handlers at `patch.dll` + `0x1070`, `0x10A0`, `0x10C0`, `0x10F0`, `0x1110`, `0x1130`.
- Their node check (`0x10001000`/`0x10001040`) accepts a pointer only if it is **not below the address of its own stack argument** and is not `0xBAADF00D` or -1: a guess about memory layout, not a validity test. At `+0x32B0F` a rejected node skips the link test and the flag byte is read anyway (`+0x32B54`). Two hooks (`+0x173D7`, `+0x3292C`) cap an index at `0x1000`.
- **Effect found:** these hooks cause **Allis's wrong path** at the start of the game (`SkipAiFix=2` fixes it; so does any setup without `patch.dll`). They do **not** cause the `ai.dll` + `0x32B54` crash: with them off it came back sooner (Madrigal, under DDrawCompat); they only made it rarer (KNOWN_CRASHES #1).
- **Soulbringer Modern:** `[Fixes] PathfindingFix` (`src/ai_fix.inc`, on by default since 0.2.5) checks all six sites and puts `ai.dll`'s own 5 bytes back, the same as `SkipAiFix=2`; GOG's jumps are put back when our DLL unloads. Credit to UCyborg, whose files showed that skipping `patch.dll` fixes Allis.

## 4. AI crash catcher (`SkipAiFix2`, shipped off)

- Replaces the exe's per-frame AI update call at `0x589FEF` (`ai->vtable[0x10](ai, [0x34FA71C], dt)`) with a jump to `0x100011E0`, which makes the same call inside a structured exception handler (`0x10001150`). An access violation inside the AI update is swallowed (returns -1) and the game continues at `0x589FF5`. With `1` it calls `Beep(1000, 200)` per catch.
- **Effect found:** with `SkipAiFix2=1` the Guard Captain crash save played on with beeps and no crash (session 15940, 2026-12-01).
- **Soulbringer Modern:** left alone; not recommended to players so far (open decision: recommend it, have the installer write it, or build a narrower guard of our own). It touches no address the mod patches.

## 5. DirectDraw layer and display

- Wraps DirectDraw for the exe and the renderer; with its scale mode it can hand the exe's video code (the FMVs) its own emulated DirectDraw object (DEVLOG 2026-12-02).
- It never switches the display mode itself: its `USER32` imports are only `CreateWindowExA`, `ShowWindow` and `EnumDisplayMonitors`.
- Writes the launcher's `LauncherConfig.ini` (e.g. `TexelCenter`; DEVLOG 2026-12-06).
- **Soulbringer Modern:** the display module (`sbm_display.asi`, DISPLAY_MODE_PLAN) logs DirectDraw creation on both sides of `patch.dll` and works with its `[Video]` options at their defaults; other values are untested (DISPLAY_MODE_PLAN risks).

## 6. Process and timing

- Pins the game to **one CPU core** (`SetProcessAffinityMask`). Under DXWrapper the shipped `SingleProcAffinity=1` does the same and is required (flicker and slowdown without it).
- **`FrameLength` (read 2026-12-08):** read at `0x10005CD3` (`GetPrivateProfileIntW("Video", "FrameLength", 16)`) into `0x1001BFDC`. Used only in its two wrapped surface `Flip` methods (vtable slot `+0x2C`): `0x10002FA0` (surface table `0x10018510`, the older interface) and `0x10003D40` (`IDirectDrawSurface7` table `0x10018710`). Each:
  1. if the game is not in front (`0x1001BEDA`, set by its window procedure from a `wParam` of 0), `Sleep(100)` and return without flipping;
  2. the real `Flip`, then (in its scaled/windowed mode) a `Blt` (`DDBLT_WAIT`) of the frame to its own surface at rectangle `0x1001BEE8`;
  3. if `FrameLength` != 0: wait until the next frame time (`0x1001BF80` / `0x1001BF98`, one per wrapper): `Sleep(3)` while more than 4 ms remain, then spin on `timeGetTime`; next time += `FrameLength`, and if that is already past, now + `FrameLength`.
  So it is a **fixed frame cap: 16 ms = 62.5 FPS by default**, steady pacing, no catch-up bursts.
- **When it applies:** only while `patch.dll` wraps DirectDraw. `DirectDrawCreateEx` (`0x10004730`) passes straight to `ddraw.dll` when `[Misc] PassThrough=1`; in the launcher (`soulbringer.exe`, `0x1001BEDC`) it always wraps; in the game (`soulbringevcnoeax.exe`, `0x1001BEE0`) it wraps only when the launcher's `[Launcher] Device` (`LauncherConfig.ini`, read at `0x10005EC6`) points at a type 2 entry of its own device table (`0x1001BFAC`, 16 bytes per entry: entry 0 type 0, then per DirectDraw adapter the first hardware Direct3D device as type 1 and every hardware device as type 2; type 1 sets `0x1001C004`, type 2 `0x1001BFD7`; `DirectDrawCreate` wraps for either).
- **On the user's PC it is not active** (2026-12-08): `Device=13`, and the display log (session 25448) shows the renderer's `DirectDrawCreateEx` passed straight through (`PATCH.DLL+486A`, the pass-through call; the renderer gets DXWrapper's object, vtable `dxwrapper.dll+758890`). The 60 FPS cap there is DXWrapper's `LimitPerFrameFPS=60`. The ~63 FPS measured on 2026-11-20 under DDrawCompat with its limiter off (DEVLOG; `Device=6` then) matches 62.5 FPS, so `FrameLength` was probably active with that device choice (not confirmed). Players whose `Device` selects a wrapped entry get both caps (DXWrapper's 60 and this 62.5; the lower wins).
- The game runs too fast above 60 FPS; the cap stays DXWrapper's job (ROADMAP 0.3 "Frame rate"). No `GetTickCount` hook: an earlier note guessed one, but its only `GetTickCount` call (`0x1000C9B3`) is the C runtime's security-cookie set-up at start.

## 6b. In the launcher and the `devopt.ini` read (2026-12-12, LAUNCHER_PLAN step A)

- **In `soulbringer.exe`** (`DllMain` `0x100023E0`, flag `0x1001BEDC`) it patches the launcher in memory (`VirtualProtect`, rel32 writes): a `jmp` over the Play routine `0x402220` to `0x100023C0`, which writes `LauncherConfig.ini` (`0x10002240` -> `0x100020D0`) and starts the game with `CreateProcessA("..\SoulbringeVCnoeax.exe", "", ..., current directory "..")` (`0x10002350`): the original registry lookup (`HKLM\Software\Infogrames\Soulbringer\1.0` `Install Dir`) and `ShellExecuteA` never run, and the EAX choice is ignored. The launcher's `devopt.ini` writes (calls at `0x402203` Quit, `0x402240` Play, `0x4023E3` close) go to `LauncherConfig.ini` instead, and its read at start (`0x401F4E`) reads `LauncherConfig.ini` (`0x10002320` -> `0x10002260`).
- **In the game** (flag `0x1001BEE0`): the `fread` of `devopt.ini` at `0x493A3E` is redirected to `0x10002340` -> `0x10002260`, which fills the five dwords from `%APPDATA%\GOG\SoulBringer\LauncherConfig.ini` `[Launcher]`: `Device`, `GraphicsMode`, `TexelCenter`, 0, 0. `devopt.ini` must still exist (the game opens it), its contents are ignored.
- **DirectDraw enumeration:** its `DirectDrawEnumerateExA` (`0x10002C10`) forwards to `ddraw.dll` with the flags forced to `DDENUM_ATTACHEDSECONDARYDEVICES`; the DX7 renderer imports it (and `DirectDrawCreateEx`) from `patch.dll`, so the renderer's device list follows the wrapper's adapter order (LAUNCHER_PLAN step B1).

## 7. Other things it touches (*unexplored*)

- The video player: `binkw32.dll` (the game folder keeps `data\BINKW32.DLL_org`, so GOG replaced the original).
- WINMM and DirectInput imports (presumably for the `[Input]` options).

## 8. Open

- `ScaleMode` values, the `[Input]` options, what changed in `binkw32.dll`; which launcher `Device` numbers select a wrapped entry (the table is built per PC from its adapters and devices).
- Whether to recommend `SkipAiFix2=1` (or a guard of our own) against the `ai.dll` crash.
- Our own pass-through `patch.dll` (`compat/`, branch `compat-patch`) is on hold since 2026-12-02.
