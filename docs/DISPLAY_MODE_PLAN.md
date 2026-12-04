# Keeping the monitor at its own resolution (DXWrapper mode switches)

Proposal written 2026-12-04 (user's request). **Nothing built yet.** Living plan: update the phase table (section 7) after every step or finding.

## 1. The problem

With the bundled DXWrapper (`third_party/dxwrapper/`, `Dd7to9=1`) the monitor changes resolution while Soulbringer starts:

- when the intro videos (Bink) begin, the screen switches to the videos' display mode;
- at the main menu it switches back to the game's resolution (3840 × 2160 on the test PC);
- skipping a video can flick the game out of fullscreen for a moment (the user sees an alt-tab).

It is a known issue in `README.md` and `third_party/dxwrapper/README.md`. Nothing breaks, but it is slow, ugly, and on some monitors a mode switch takes seconds. Under Narzoul's DDrawCompat, which we bundled until 0.2.0-beta.3, it **never** happened.

### What is known (DEVLOG 2026-12-03, logs of 2026-12-04)

- **The intro videos ask for 640 × 480.** The exe's own video module creates DirectDraw (exe `0x6A11E7` and `0x6A29F5`, through GOG's `patch.dll`) and sets the videos' mode; the renderer later sets the game's mode (the launcher's choice, native 3840 × 2160).
- **DXWrapper carries the request out literally.** With `Dd7to9`, every DirectDraw display mode becomes a Direct3D 9 device of that size; in exclusive fullscreen the graphics driver then switches the monitor to it. `FullscreenWindowMode=1` gives a borderless window but still calls `Utils::SetDisplaySettings` (in `UpdatePresentParameter`) and switches the monitor anyway.
- **GOG's `patch.dll` does not switch modes itself:** its imports from `USER32` are only `CreateWindowExA`, `ShowWindow` and `EnumDisplayMonitors` (no `ChangeDisplaySettings`). Every switch goes through DirectDraw, i.e. DXWrapper.
- **DXWrapper's own options did not fix it.** Tried by the user: `FullscreenWindowMode` (2026-12-03), then on 2026-12-04 "DXWrapper's closest equivalents" (`DdrawUseNativeResolution`, `DdrawMaintainAspectRatio`, window mode; exact combinations not recorded): "they don't really work".
- **Our renderer proxy is loaded too late to help with the intro.** Session 20076 (2026-12-04): the game started at 01:25:49, DXWrapper created the videos' DirectDraw devices at 01:25:50, and `D3d7Lib.dll` (Soulbringer Modern) was loaded at 01:25:56. Whatever the intro does to the display is over before any of our code runs.
- Not yet explained: in that run DXWrapper also created devices at 2560 × 1440 and 1920 × 1080 (the user's setting experiments, or the launcher's mode list?). Phase 0 answers it.

## 2. Why DDrawCompat never had the problem

Read in DDrawCompat's source, v0.7.2 (the version we bundled), `DDrawCompat/Win32/DisplayMode.cpp` and `Config/Settings/DisplayResolution.cpp`, on 2026-12-04:

1. **It intercepts every mode change.** DDrawCompat hooks Windows' `ChangeDisplaySettingsExA`/`W`, where every DirectDraw `SetDisplayMode` ends up. For a request of 640 × 480 it checks that the mode is in the monitor's list, records it as the **emulated display mode** (what the game is told it has), and then **replaces the size** with the one from its `DisplayResolution` setting before calling Windows.
2. **`DisplayResolution` defaults to `desktop`**: the resolution saved in Windows' display settings (`EnumDisplaySettingsEx(..., ENUM_REGISTRY_SETTINGS)`), 3840 × 2160 here. The monitor is already in that mode, so nothing visibly changes. (`DisplayRefreshRate` does the same for the refresh rate. Its other value, `app`, would switch the monitor like DXWrapper does.)
3. **It keeps the fiction consistent.** Its hooks of `EnumDisplaySettings`, `GetSystemMetrics`, `GetMonitorInfo` and `GetDeviceCaps` report the emulated mode, so the game and Bink believe the screen is 640 × 480 and draw a 640 × 480 picture.
4. **It scales when presenting.** DDrawCompat composes the primary surface itself and stretches the emulated 640 × 480 picture to the real screen. When the game then asks for 3840 × 2160, that is the real mode already: again no switch.

So the user got this behaviour without setting anything. DDrawCompat is no longer an option: it is treated as the cause of the `ai.dll` crash (KNOWN_CRASHES #1, user's decision 2026-12-02; an older version may not crash, memory note "Older DDrawCompat lead"). DXWrapper's built-in DDrawCompat (v0.3.2, `DDrawCompat32=1`) did not seem to be active in the user's test.

## 3. Why DXWrapper does not, and why we can't just set it

DXWrapper's design ties the Direct3D 9 device to the mode the game sets; its options change the window around it (`EnableWindowMode`, `FullscreenWindowMode`) or the device size (`DdrawUseNativeResolution`, `DdrawOverrideWidth`/`Height`), but in the user's tests none kept the monitor still through the intro and the main menu. Going on with combinations is what the user wants to stop; the aim is a fix that works with the shipped `dxwrapper.ini` and does not depend on DXWrapper's options.

## 4. How we intend to fix it

### 4.1 An early module

The fix must be in place before the exe's first `DirectDrawCreate`, so it can't live in the renderer proxy. Plan: a **small second DLL of ours, `SoulbringerModern\sbm_display.dll`** (name to settle), loaded at process start:

| How to load it early | For | Against |
|---|---|---|
| **DXWrapper `LoadCustomDllPath`** (in `[Compatibility]` of `dxwrapper.ini`) | no game file touched; DXWrapper is loaded with the exe (the exe imports `patch.dll`, which imports `DDRAW.dll`) | only works through DXWrapper; players who keep their own `dxwrapper.ini` don't get it (the installer never overwrites one); when DXWrapper loads it relative to everything else is to be checked |
| DXWrapper `LoadPlugins=1` + an `.asi` file | the same | loads every `.asi` in the folder |
| Our own `ddraw.dll` in front of DXWrapper's stub | independent of DXWrapper's settings | one more layer in the most fragile place; installer changes |

| Ultimate ASI Loader (ThirteenAG, MIT) as `dinput.dll` | free name in the game folder; the exe imports `DINPUT.DLL`, so it loads at start; independent of `dxwrapper.ini` | one more third-party DLL to bundle and install; a layer in front of DirectInput (our HUD mouse patch) |

**DXWrapper stays the wrapper** (user, 2026-12-04: it works well with Soulbringer and has caused no crashes). The module is built as an `.asi` (a DLL exporting `InitializeASI`), so any of these can load it; the Ultimate ASI Loader is kept as the fallback if DXWrapper's loading turns out too late or the `dxwrapper.ini` line can't reach players.

**Proposed: `LoadCustomDllPath`**, set in the shipped `dxwrapper.ini`, with `install.bat` adding the line to an existing `dxwrapper.ini` that has it empty (to decide). The module does nothing in the launcher (`Soulbringer.exe` also loads DXWrapper) and nothing with `[Debug] Stock=1`. Same rules as the main DLL: no C runtime, verify before patching, restore on unload, logs under `SoulbringerModern\logs\` only with `Log=1`.

### 4.2 Phase 0: measure (logging only, changes nothing)

The module logs, with times and callers (exe, Bink, `patch.dll`, renderer, DXWrapper):

- every `DirectDrawCreate`/`DirectDrawCreateEx` and, on the objects returned, `SetCooperativeLevel` and `SetDisplayMode` (vtable entries patched in place, as in `dinput_mouse.inc`);
- `ChangeDisplaySettingsExA`/`W` and the display mode before and after;
- the game window: `CreateWindowExA`, `SetWindowPos`, `MoveWindow`, `ShowWindow`, styles and size, and which code made the call (GOG hooks some of these too).

Exit check: for the intro, a skipped video, and the main menu, we know which mode is asked for, by whom, and what actually changes the monitor (driver at device creation, `ChangeDisplaySettings`, or both). This decides between 4.3 and 4.4.

### 4.3 Option A: DXWrapper's window mode, with the window held at full screen (try first)

In window mode (`EnableWindowMode=1`, `WindowModeBorder=0`, `FullscreenWindowMode=0`) DXWrapper does not need exclusive fullscreen, and a windowed Direct3D 9 `Present` stretches the back buffer to the window's client area. Our module keeps the game window **borderless at the monitor's full size** whenever the game, GOG or DXWrapper try to resize it to 640 × 480, and blocks any `ChangeDisplaySettings` that is a mode switch on that monitor (answering "successful", as DDrawCompat does).

- The 4:3 videos must not be stretched to 16:9: DXWrapper's `DdrawMaintainAspectRatio`, or our module pillarboxes them (present to a 4:3 rectangle).
- Small, if phase 0 shows the window size is what goes wrong when the user tried window mode.

### 4.4 Option B: DDrawCompat's method, done by us (if A fails)

The module answers `SetDisplayMode(640, 480)` itself, tells the game and Bink that the screen is 640 × 480 (the queries of section 2, step 3), keeps DXWrapper's device at the desktop size, and scales the videos' 640 × 480 picture up (4:3, pillarboxed) where Bink hands it over (its DirectDraw surface, or `BinkCopyToBuffer` in `binkw32.dll`). Closest to what worked before, but the most code, and it sits between Bink, GOG's emulated DirectDraw and DXWrapper.

### 4.5 Setting

One switch, on by default, e.g. `[Display] KeepDesktopResolution=1` (name to decide); classified as changing the picture, so `Stock=1` turns it off (CLAUDE.md "Settings"). Shipped ini comment: "1 = the monitor stays at its resolution while the intro videos play".

## 5. Tests

- **Offline:** the plain-C decisions (is this request a mode switch? which rectangle for a 4:3 picture on this monitor?) in `tests/display/`, wired into `replay.py`; the stock test learns the new key.
- **In game (4K, 16:9):** start with intros, skip each video, let one play out, main menu, new game, load a save, alt-tab in the menu and in play, quit. Pass = the monitor never changes mode (no black flash; Windows' mode stays 3840 × 2160 at its refresh rate), videos at 4:3 in the middle, the game's picture and HUD mouse as before, frame rate and v-sync unchanged.
- Later: the resolution pass (1080p, 1440p, 16:10).

## 6. Risks and open questions

- **Load order:** is a `LoadCustomDllPath` DLL loaded before the exe's first `DirectDrawCreate`? Phase 0 shows it; if not, the `ddraw.dll` route.
- **GOG's `patch.dll`** wraps window creation and DirectDraw for the exe (its own emulated DirectDraw object for the videos when its scale mode asks for it; DEVLOG 2026-12-02): our hooks must work with or under its layer.
- **Window mode side effects** (option A): v-sync and frame pacing through the desktop compositor, alt-tab, the cursor leaving the window, the HUD mouse mapping (`dinput_mouse.inc` works from the game's screen size and should not change).
- **The refresh rate:** the monitor runs at 144 Hz; with the mode never changing, the 60 FPS limit (`LimitPerFrameFPS`) and v-sync must still hold the game at 60.
- **Players' own `dxwrapper.ini`** (installer never replaces one): how they get the `LoadCustomDllPath` line (`install.bat` adding it when empty, or the Ultimate ASI Loader fallback).
- Before building: the user's exact DXWrapper combinations from 2026-12-04 and what each did, so phase 0 doesn't repeat them.
- Seen while reading the logs, unrelated: ~300 "Error occurred in the application" lines (read faults inside `KERNEL32`) in DXWrapper's log at 01:25:57, one second after our DLL loaded; probably harmless memory probes, unconfirmed.

## 7. Phases

| Phase | What | Exit check | Status |
|---|---|---|---|
| 0 | Early module (`.asi`), logging only; loaded by DXWrapper (`LoadPlugins=1` or `LoadCustomDllPath` in the test folder's `dxwrapper.ini`) | load order confirmed; every mode request and window change of the intro and main menu logged with its caller | not started |
| 1 | Option A: window mode + window held full screen + mode switches blocked | no mode change from start to gameplay at 4K; videos 4:3 | not started |
| 2 | Option B, only if A fails | the same | not started |
| 3 | Setting, Stock, installer (`dxwrapper.ini` line), README known issue removed, CHANGELOG | replay ALL PASSED; user's play test | not started |
