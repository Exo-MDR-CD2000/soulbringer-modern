# Display module: one screen size, our own window modes, FMVs without mode switches

Proposal written 2026-12-04 (user's request); **rewritten the same day with the user's design**: our own module handles all display modes and the monitor, DXWrapper keeps the frame cap, v-sync and DPI. **Status (2026-12-04): phase 0 done; phase 1 (videos without a mode switch, borderless, the logo screen) works in game behind `[Debug] FmvNoModeSwitch=1` (ships 0); phase 2 designed (6.7, user's decisions taken); 2a run done, 2b passed in game (6.8), 2c built, next the user's 2c run.** Living plan: update the phase table (section 6) after every step or finding.

## 1. The problem

With the bundled DXWrapper (`third_party/dxwrapper/`, `Dd7to9=1`) the monitor changes resolution while Soulbringer starts:

- when the intro videos (Bink) begin, the screen switches to the videos' display mode;
- at the main menu it switches back to the game's resolution (3840 × 2160 on the test PC);
- skipping a video can flick the game out of fullscreen for a moment (the user sees an alt-tab).

It is a known issue in `README.md` and `third_party/dxwrapper/README.md`. Nothing breaks, but it is slow, ugly, and on some monitors a mode switch takes seconds. Under Narzoul's DDrawCompat, which we bundled until 0.2.0-beta.3, it **never** happened.

### What is known (DEVLOG 2026-12-03, logs of 2026-12-04)

- **The intro videos ask for 640 × 480.** The exe's own video module creates DirectDraw (exe `0x6A11E7` and `0x6A29F5`, through GOG's `patch.dll`) and sets the videos' mode; the renderer later sets the game's mode (the launcher's choice, native 3840 × 2160 here).
- **DXWrapper carries every request out literally.** With `Dd7to9`, every DirectDraw display mode becomes a Direct3D 9 device of that size; in exclusive fullscreen the graphics driver then switches the monitor to it. `FullscreenWindowMode=1` gives a borderless window but still calls `Utils::SetDisplaySettings` (in `UpdatePresentParameter`) and switches the monitor anyway.
- **GOG's `patch.dll` does not switch modes itself:** its `USER32` imports are only `CreateWindowExA`, `ShowWindow` and `EnumDisplayMonitors` (no `ChangeDisplaySettings`). It does have its own display options in `Config.ini` (`Windowed`, `WindowWidth`/`WindowHeight`, `ScaleMode`) and hands the exe's video code its own emulated DirectDraw object when its scale mode selects it (DEVLOG 2026-12-02).
- **DXWrapper's own options did not fix it.** Tried by the user: `FullscreenWindowMode` (2026-12-03), then on 2026-12-04 the closest equivalents (`DdrawUseNativeResolution`, `DdrawMaintainAspectRatio`, window mode; exact combinations not recorded): "they don't really work". **User, 2026-12-04: relying on DXWrapper's settings for this does not help; our module should handle all of the monitor switching.**
- **Our renderer proxy is loaded too late.** Session 20076 (2026-12-04): the game started at 01:25:49, DXWrapper created the videos' DirectDraw devices at 01:25:50, and `D3d7Lib.dll` (Soulbringer Modern) was loaded at 01:25:56. The intro's display setup is over before any of our renderer code runs.
- Not yet explained: in that run DXWrapper also created devices at 2560 × 1440 and 1920 × 1080 (the user's setting experiments, or the launcher's mode list?). **Answered by phase 0 (6.2):** the exe probes every DirectDraw device (one per monitor) at start, and DXWrapper makes a device for each probe; the sizes follow the monitors (8320 × 2160, the whole desktop, in the phase 0 run).

## 2. Why DDrawCompat never had the problem

Read in DDrawCompat's source, v0.7.2 (the version we bundled), `DDrawCompat/Win32/DisplayMode.cpp` and `Config/Settings/DisplayResolution.cpp`, on 2026-12-04:

1. **It intercepts every mode change.** DDrawCompat hooks Windows' `ChangeDisplaySettingsExA`/`W`, where every DirectDraw `SetDisplayMode` ends up. For a request of 640 × 480 it checks that the mode is in the monitor's list, records it as the **emulated display mode** (what the game is told it has), and then **replaces the size** with the one from its `DisplayResolution` setting before calling Windows.
2. **`DisplayResolution` defaults to `desktop`**: the resolution saved in Windows' display settings (`EnumDisplaySettingsEx(..., ENUM_REGISTRY_SETTINGS)`), 3840 × 2160 here. The monitor is already in that mode, so nothing visibly changes. (`DisplayRefreshRate` does the same for the refresh rate. Its other value, `app`, would switch the monitor like DXWrapper does.)
3. **It keeps the fiction consistent.** Its hooks of `EnumDisplaySettings`, `GetSystemMetrics`, `GetMonitorInfo` and `GetDeviceCaps` report the emulated mode, so the game and Bink believe the screen is 640 × 480 and draw a 640 × 480 picture.
4. **It scales when presenting.** DDrawCompat composes the primary surface itself and stretches the emulated 640 × 480 picture to the real screen. When the game then asks for 3840 × 2160, that is the real mode already: again no switch.

DDrawCompat is no longer an option: it is treated as the cause of the `ai.dll` crash (KNOWN_CRASHES #1, user's decision 2026-12-02; an older version may not crash, memory note "Older DDrawCompat lead"). DXWrapper's built-in DDrawCompat (v0.3.2, `DDrawCompat32=1`) did not seem to be active in the user's test.

## 3. Goals (user, 2026-12-04)

1. **Our module handles all monitor and window handling**; DXWrapper's display settings are not relied on.
2. **Three modes**: windowed, borderless fullscreen, exclusive fullscreen.
3. **The game runs at the resolution chosen in the game's launcher**, in every mode.
4. **The FMVs never switch the resolution**, in any mode: scaled up or down to fit, kept at 4:3, centred (black bars).
5. **Escape still skips the FMVs.**
6. **DXWrapper keeps the frame cap and v-sync** (`LimitPerFrameFPS=60`, `EnableVSync=1`), and its DPI setting (`ConfigureDpiAwareness=5`) keeps working (section 5.6).

## 4. The core rule: DXWrapper sees one display mode per session

The module sits **in front of DXWrapper, on the DirectDraw side**, where the exe, the video player and the renderer talk to DirectDraw:

- Every `SetDisplayMode` from the game or the videos is **recorded as the emulated mode** and answered "done". DirectDraw queries about the display (`GetDisplayMode`, surface descriptions of the primary, and the Windows calls in section 2 step 3 where the game uses them) report the emulated mode, so the game and Bink draw what they asked for.
- DXWrapper is only ever asked for **one mode: the launcher's resolution**. Its Direct3D 9 device never changes size, so the monitor never switches after start.
- What the game draws at the emulated size (only the videos, 640 × 480) is **scaled into the screen by us** (section 5.3). When the game asks for the launcher's resolution, the emulated mode equals the real one and nothing is scaled: the game's own drawing goes through untouched.

This is DDrawCompat's method one level higher (DirectDraw instead of Windows' display settings), so it does not depend on how DXWrapper handles display modes internally.

## 5. Design

### 5.1 Loading: an early module through DXWrapper

- A small DLL of ours built as an `.asi` (exports `InitializeASI`), e.g. `sbm_display.asi`, **loaded by DXWrapper itself** at process start: `[Plugins] LoadPlugins = 1` with the file in `scripts\`, or one `[General] LoadCustomDllPath = …` line (DXWrapper's source: both run in its `DLL_PROCESS_ATTACH`, under the loader lock, so the module only installs hooks there). DXWrapper loads with the exe (the exe imports GOG's `patch.dll`, which imports `DDRAW.dll`), before the intro's `DirectDrawCreate`.
- **DXWrapper stays the wrapper** (user, 2026-12-04). The Ultimate ASI Loader (as `dinput.dll`) is only a fallback, if DXWrapper's loading proves too late or players' own `dxwrapper.ini` can't get the line.
- The module does nothing in the launcher (`Soulbringer.exe` also loads DXWrapper) and nothing with `[Debug] Stock=1`. Same rules as the main DLL: no C runtime, verify before patching, undo on unload, log under `SoulbringerModern\logs\` only with `Log=1`.

### 5.2 The launcher's resolution

**Superseded by phase 0 (6.2): `devopt.ini` is binary and holds no resolution;** phase 1 uses the desktop mode as the target (the launcher at native), phase 2 decides how to learn a lower launcher resolution before the video. Original text: the launcher writes its display choice to `data\devopt.ini` (seen 2026-12-02, when a launcher crash left it empty). The module reads it at start-up, so it knows the target size before the intro. If the file is missing or unreadable: the desktop resolution, and a log line. To confirm in phase 0: the keys, and that the game's own mode request matches them.

### 5.3 FMVs scaled, 4:3, centred

- The video player draws each frame into a DirectDraw surface (the primary or a back buffer of the 640 × 480 mode). The module gives the video code a **private surface of the emulated size** and, on each flip/blit to the screen, **stretches it onto the real screen** into the largest 4:3 rectangle that fits, centred, the rest black.
- Up or down as needed (4K: up 4.5×; a small window: down), with smooth (bilinear) filtering.
- Which surface and which call carry the frame (Bink's copy into a locked surface, a `Blt`, a `Flip`), and whether they go through GOG's emulated DirectDraw, is phase 0's main question.
- Widescreen videos are not possible: the FMVs are 4:3 pictures.

### 5.4 Escape still skips

The game's video loop reads the keyboard itself (DirectInput or window messages); the module does not touch input, so Escape keeps working. Skipping should also stop flicking out of fullscreen, which came from the mode switch. In windowed mode the window must have focus, as for any game. Tested in every mode (section 7).

### 5.5 The three modes (`[Display] Mode`, name to settle)

| Mode | What the module does | Monitor switches |
|---|---|---|
| **borderless** (proposed default) | a window with no border covering the monitor; Direct3D 9 windowed presentation; the game is drawn at the launcher's resolution and stretched to the monitor if they differ (4:3 FMVs still centred) | never |
| **windowed** | a normal window whose client area is the launcher's resolution, centred on the monitor; optionally the cursor kept inside while playing | never |
| **fullscreen** (exclusive) | Direct3D 9 exclusive fullscreen at the launcher's resolution | **once** at start, only if the launcher's resolution differs from the desktop's (unavoidable by definition), then never; none if they match |

- The module owns the game window: its style, size and position (hooks on `CreateWindowExA`, `SetWindowPos`, `MoveWindow`, `SetWindowLongA`, `ShowWindow` for the game window only), and keeps it at the mode's size whatever the game, GOG or DXWrapper request.
- How the module makes DXWrapper present windowed or exclusive (match DXWrapper's `EnableWindowMode` per mode in the shipped ini, or set the windowed flag where DXWrapper creates its Direct3D 9 device) is decided after phase 0. DXWrapper reads its ini before the module is loaded, so the module can't change DXWrapper's settings at run time.
- Alt-tab: borderless and windowed just lose focus; exclusive must restore its device without a second mode switch.

### 5.6 What stays with DXWrapper

- **Frame cap and v-sync:** `LimitPerFrameFPS = 60` and `EnableVSync = 1`. They act where frames are presented, so they work in all three modes. In windowed and borderless mode v-sync goes through Windows' desktop compositor: to check for smoothness on the 144 Hz test monitor. Doing this ourselves would only duplicate DXWrapper.
- **DPI: `ConfigureDpiAwareness = 5`** (per-monitor v2) is **not affected** by the module. DXWrapper sets the process's DPI awareness at start; the module only reads sizes and moves its window. With per-monitor v2 the sizes Windows reports are real pixels, which is what the module needs (a window of exactly the launcher's resolution, the monitor's full rectangle). The module never sets DPI awareness itself. One point to handle: when a window is moved to a monitor with a different scale, Windows sends `WM_DPICHANGED` with a suggested new size; the module keeps the game's pixel size instead. (If Windows' own "high DPI scaling override" is set on the exe, it takes precedence over DXWrapper's setting, as before; the test PC's logs show `HighDpiAware` in the compatibility layer.)
- Everything else DXWrapper does (Direct3D 7 to 9, `SingleProcAffinity`) is unchanged.

### 5.7 Settings

- `[Display] Mode = borderless | windowed | fullscreen` (names and default to settle with the user), on through the module; `Stock=1` gives the game's own behaviour (the module passes everything through). Classified for `Stock` like every setting (CLAUDE.md "Settings").
- Possibly later: `[Display] FmvFilter` (smooth / sharp), `[Display] ConfineCursor` (windowed). Not before they are needed.
- The resolution itself is **not** a setting of ours: it is the launcher's.
- The shipped `dxwrapper.ini` gets the module's loading line; DXWrapper's own display settings stay at what works with the module (decided in phase 1).

## 6. Phases

| Phase | What | Exit check | Status |
|---|---|---|---|
| 0 | Early module, **logging only**, loaded by DXWrapper (`LoadPlugins=1` in the test folder) | load order confirmed (before the intro's `DirectDrawCreate`); every `DirectDrawCreate`, `SetCooperativeLevel`, `SetDisplayMode`, surface creation, `Lock`/`Blt`/`Flip` of the video code and window change logged with its caller (exe, Bink, `patch.dll`, renderer, DXWrapper); `devopt.ini` keys; which path GOG's emulated DirectDraw takes | **done 2026-12-04** (design 6.1, results 6.2: session 21548; every item of the exit check answered; `devopt.ini` has no keys, it is 20 binary bytes) |
| 1 | **One mode per session + FMV scaling, borderless only** (the test PC's case: launcher = native 4K) | no mode change from start to gameplay; videos 4:3 centred and smooth; Escape skips without a flick; the game, HUD mouse, 60 FPS and v-sync as before | **designed 2026-12-04** (6.3: 1a emulated video mode + private 640 × 480 surface presented by a stretching `Blt`, 1b borderless); the user's decisions taken (module sets D3D9 windowed; `[Debug] FmvNoModeSwitch`; nearest-pixel stretch accepted for now); **1a built 2026-12-04** (6.4), offline and smoke tests pass, in the test folder; **1a passed in game 2026-12-04** (no monitor change, 4:3 centred, ~7 ms per present; DEVLOG); mouse kept on the game's monitor by DXWrapper's `EnableCursorClip = 1` (shipped); **1b built 2026-12-04** (6.5; offline, smoke and replay tests pass; in the test folder); **first 1b run 2026-12-04: log clean** (both game devices windowed, 0 refused, no mode change, one alt-tab without device loss; DEVLOG); user's view: the logo screen after the videos was broken (small, then black), **fixed** (6.6: logo 4:3 until the menu's first frame, one brief flicker accepted by the user, our copies freed after it; run 18:22 clean); no other problem reported. **Phase 1 working in game; all of it still behind `[Debug] FmvNoModeSwitch=1` (ships 0) until phase 3.** Next: phase 2 |
| 2 | **Windowed and exclusive fullscreen**; alt-tab in each; launcher resolution below native (e.g. 1080p on the 4K monitor) | the mode table in 5.5 holds in all three modes | **designed 2026-12-04** (6.7: 2a a logged run at 1080p, 2b borderless below native, 2c windowed, 2d exclusive); decisions taken (W1 remembered size, W2 black bars, W3 fixed window, W4 `[Debug] DisplayMode` 0/1/2); **2a run 2026-12-04 20:45** (6.8: no monitor switch, but the picture in the top left quarter: 1a had emulated the renderer's 1080p too; `devopt.ini` unchanged); **2b built 2026-12-04** (6.8; smoke and replay pass; installed, SHA-1 `6193f276632b`); **2b passed in game 2026-12-04** (three runs at 1080p: no monitor switch, the picture over the whole monitor, alt-tab and cursor fine; the bars for other aspects not working yet: `Present` never called); **2c built 2026-12-04** (6.8: `[Debug] DisplayMode=1`, fixed window centred in the work area, remembered size; smoke and replay pass; installed, SHA-1 `afbbcfd57111`); first 2c runs: video stretched, logo black, title bar unreachable (6.8), fixed (video at the monitor's mode mapped to the window, style kept, cursor locked in the window; SHA-1 `78f0fb28d1ee`); second 2c runs: the window jumped during the videos and logo, the title bar's buttons out of reach; fixed (window procedure wrapped, place kept, drags remembered; cursor locked only after a click in the picture; SHA-1 `cb9765784e91`); third run (22:15): window place and lock-after-click work, but the Windows pointer invisible over the title bar; fixed (pointer shown over the frame; SHA-1 `c53bff7671ed`); fourth run (22:24): restored on the second monitor; fixed (the window's monitor remembered across minimise; SHA-1 `c179b7306432`); **2c passed in game 2026-12-04 22:28/22:29** (restore on the same monitor, close button, pointer over the title bar; dragging not yet tried); drag run (22:32): DXWrapper snapped the window to the corner while dragged; fixed (SHA-1 `bcbb8bf82050`); drag passed (22:37/22:38); the videos played at the previous start's size after a launcher change; the launcher's choice (`LauncherConfig.ini` `GraphicsMode`) is now learned per size (SHA-1 `f0353510b72d`); learning run (22:49-22:50) passed, 2c done; **2d built 2026-12-04** (exclusive: devices left fullscreen, the renderer's resolution passes, videos without a switch, logo without the overlay; SHA-1 `9602d2517487`); **2d runs 2026-12-04 23:04-23:10** (6.8): at 3840x2160 videos, logo, menu and game fine with no monitor switch, the first alt-tab back fine; **the second return from alt-tab ends the game** (DXWrapper cannot restore the device: KNOWN_CRASHES #3, 2 of 2); test without our module (23:17: one alt-tab fine); **decided (user): exclusive fullscreen is DXWrapper's alone**, `DisplayMode=2` turns the module's display handling off (SHA-1 `46f524a78952`); the module owns borderless and windowed |
| 3 | **Settings, `Stock`, installer, docs**: `[Display] Mode`, the `dxwrapper.ini` line (and existing ini files), README known issue removed, CHANGELOG | replay ALL PASSED; the user's play test in each mode | **3a settings done 2026-12-04** (6.9: `[Display] Mode` = borderless (default, user) / windowed / exclusive (DXWrapper alone); `FmvNoModeSwitch` and `DisplayMode` removed; smoke and replay pass; SHA-1 `82e682f08278`); **3b shipped 2026-12-04** (6.10: the module in the zip, `install.bat` puts it in `scripts\`, `LoadPlugins = 1` in the shipped `dxwrapper.ini` and in one an earlier install put there; README, CHANGELOG; installer dry runs pass); next: the user's play test in each mode, then a release candidate |

### 6.1 Phase 0 design (2026-12-04)

Imports read on 2026-12-04 (`llvm-readobj --coff-imports`, test folder files):

| Module | DirectDraw | Window / display calls it imports |
|---|---|---|
| `SoulbringeVCnoeax.exe` | `PATCH.DLL`: `DirectDrawCreate`, `DirectDrawEnumerateA` | `CreateWindowExA`, `SetWindowPos`, `SetWindowLongA`, `ShowWindow`, `DestroyWindow`, `AdjustWindowRectEx`, `BringWindowToTop`, `LockWindowUpdate` (GOG hooks four of these in the exe's import table) |
| `patch.dll` (GOG) | `DDRAW.dll`: `DirectDrawCreate`, `DirectDrawCreateEx`, `DirectDrawEnumerateExA` | `CreateWindowExA`, `ShowWindow`, `EnumDisplayMonitors`, `GetMonitorInfoA` |
| `BINKW32.DLL` | none | **`ChangeDisplaySettingsA`**, `CreateWindowExA`, `DestroyWindow` (new: the video player can switch the monitor itself) |
| `D3d7Lib_orig.dll` (renderer) | `PATCH.dll`: `DirectDrawCreateEx`, `DirectDrawEnumerateExA` | `SetWindowPos` |
| `dxwrapper.dll` | (its own) | `ChangeDisplaySettingsA`/`ExA`/`ExW`, `SetWindowPos`, `SetWindowLongA`/`W`, `ShowWindow(Async)`, `SetWindowPlacement`, `ClipCursor`, … |

The logging module `sbm_display.asi` (source `src/display/`, built by `build.sh` as `build/sbm_display.asi`):

- **Loading:** `InitializeASI` and `DllMain` both start it (once), so `LoadPlugins` and `LoadCustomDllPath` both work. It pins itself in memory (never unloaded, so its hooks never point into freed code). It does nothing in the launcher (`Soulbringer.exe`) and nothing unless `SoulbringerModern.ini` `[Debug] DisplayLog=1` (and not `Stock=1`). Log: `SoulbringerModern\logs\<start time>_<exe>_<pid>_display.log`, module base names only (no paths).
- **Start-up line:** time since process start, which of `patch.dll`, `ddraw.dll`, `dxwrapper.dll`, `BINKW32.DLL`, `D3d7Lib*.dll` are loaded, the monitor's current and registry mode, the process's DPI awareness, `data\devopt.ini` (its lines) and whether GOG's `Config.ini` exists.
- **DirectDraw creation:** the exe's import of `PATCH.DLL!DirectDrawCreate` and `patch.dll`'s imports of `DDRAW.dll!DirectDrawCreate`/`Ex` are re-pointed (import-table entries GOG does not touch), so both sides are seen: what the exe gets from GOG, and what GOG gets from DXWrapper. Renderers loaded later through the exe's `LoadLibraryA` get the same for `PATCH.dll!DirectDrawCreateEx`.
- **DirectDraw objects:** entries patched in each object's existing vtable (never the vtable pointer), once per vtable, originals kept per vtable: `QueryInterface` (follows `IDirectDraw`/`2`/`4`/`7` and surfaces 1–7), `SetCooperativeLevel`, `SetDisplayMode` (3 and 5 arguments), `RestoreDisplayMode`, `GetDisplayMode`, `CreateSurface`, `FlipToGDISurface`; surfaces `Blt`, `BltFast`, `Flip`, `Lock`, `Unlock`, `GetAttachedSurface`. Per-frame calls are counted per caller; the first few of each are logged in full, the counts are written every 10 s while they change and at exit.
- **Window and monitor calls of every module** (Bink, DXWrapper, GOG, the exe, the renderer): `user32` functions hot-patched in place (the `mov edi,edi` prologue, an existing hot-patch chained, anything else left alone and logged): `CreateWindowExA`/`W`, `DestroyWindow`, `ShowWindow`, `ShowWindowAsync`, `SetWindowPos`, `MoveWindow`, `SetWindowLongA`/`W`, `SetWindowPlacement`, `ChangeDisplaySettingsA`/`W`/`ExA`/`ExW`.
- **Callers:** return address as `module+offset`, plus up to two outer frames through the frame-pointer chain when they fall in a module (e.g. `patch.dll+… <- SoulbringeVCnoeax.exe+…`).
- **Monitor watcher:** a thread checks the primary monitor's mode and the foreground window every 100 ms and logs every change (`monitor: 3840x2160@144 -> 640x480@60`), the independent record of when the monitor switches.
- Not hooked in phase 0: Direct3D 9 (DXWrapper's own log lists its devices), window messages.
- **Hooking on the test PC (smoke test, 2026-12-04):** `user32`'s exports are a mix: most start `mov edi,edi; push ebp; mov ebp,esp` with int3 padding before (hot-patched), some are `jmp [slot]` import thunks (the slot re-pointed), and in one run `ChangeDisplaySettingsW`/`ExA`/`ExW` had the previous function's last bytes right before them (no free bytes), so the module also patches the 5-byte frame prologue itself and calls the original through a trampoline. Which form a function had differed between runs of the same test program; the log names the form and the original bytes for every hook.
- **Test folder:** `scripts\sbm_display.asi`, `dxwrapper.ini` `LoadPlugins = 1`. Smoke test `tests/display/smoke.sh` (Windows: loads the module into a test exe, checks hooks, a fake DirectDraw object and the log).

### 6.2 Phase 0 results (session 21548, 2026-12-04 16:37, 40 s; launcher at native 3840 x 2160)

The user's run: `SoulbringerModern\logs\2026-12-04_16-37-12_SoulbringeVCnoeax_21548_display.log`, with DXWrapper's log of the same run. The video played about 1.1 s (28 frames) before it was skipped; nothing went wrong.

**Load order.** The module started (from DXWrapper's `DllMain`, then `InitializeASI`) with `patch.dll`, `ddraw.dll`, `dxwrapper.dll`, `d3d9.dll` loaded and `BINKW32.DLL` and the renderers not yet. The exe's first `DirectDrawCreate` came 172 ms later; Bink was loaded at 1.56 s, the renderers at 3.5 s. **Early enough**, through DXWrapper alone.

**Hooks in the game process.** DXWrapper had hooked several `user32` functions before us (`CreateWindowExA`/`W` hot-patched, `DestroyWindow` and `ChangeDisplaySettingsExA`/`ExW` with a jump at the start); the module chained onto all of them. Nothing failed.

**GOG's `patch.dll` passes DirectDraw through.** With no `Config.ini` (defaults), the exe's `DirectDrawCreate` returns DXWrapper's own object (vtable in `dxwrapper.dll`), and so does the renderer's `DirectDrawCreateEx`: no GOG emulated or wrapper object is in the way (DEVLOG 2026-12-02 read that GOG always wraps the renderers' object; in this run it did not). The module can act on DXWrapper's objects directly.

**What happens, in order:**

| Time | Who | What |
|---|---|---|
| 0.17–0.41 s | exe (`+2A29FA`, its display probe) | `DirectDrawCreate` for each of the 4 DirectDraw devices it enumerates (one per monitor), `SetCooperativeLevel` exclusive then normal on a hidden window; DXWrapper makes a probe device of **8320 x 2160** each time (the whole desktop of several monitors: this explains the odd device sizes seen before). No monitor change. |
| 0.48 s | exe (`+2A11EC`) | `DirectDrawCreate`, `QueryInterface` → `IDirectDraw2`, new window, `SetCooperativeLevel` exclusive (`0x53`) |
| 0.49 s | **DXWrapper** (`dxwrapper.dll+181633`) | `ChangeDisplaySettingsExA` 640 x 480 x 32 → **monitor 3840 x 2160 → 640 x 480** (watcher at 0.78 s); DXWrapper's Direct3D 9 device 640 x 480 |
| 1.23 s | exe (`+2A3E83`) | `SetDisplayMode` 640 x 480 x 16 returns (DXWrapper did the switch inside it) |
| 1.23 s | exe (`+2A3787`) | `CreateSurface`: primary with 1 back buffer, 640 x 480 x 16 (surf1, back buffer surf2); clears them with `Blt` (colour fill) and one `Flip` |
| 1.6–2.7 s | exe (`+18B5C9`, the video loop) | **each video frame: `Lock` of the primary itself (surf1, flags `DDLOCK_WAIT`, pitch 1280), Bink copies the frame into it, `Unlock`**; 28 times, 25 per second; no `Flip`, no `Blt` per frame |
| 2.75 s | exe (`+18A1AB`, `+18A1E9`) | video over: window style `WS_POPUP`, `SetWindowPos` 3840 x 2160 |
| 2.82 s | **d3d9.dll** (`+746A4`) | `ChangeDisplaySettingsExA(NULL)` when DXWrapper's 640 x 480 device is released → **monitor back to 3840 x 2160** (watcher at 3.13 s) |
| 4.4 s | renderer (`D3d7Lib_orig.dll+13BE`) | `SetDisplayMode` 3840 x 2160 x 32: already the monitor's mode, **no switch**; primary + back buffer 3840 x 2160, then the game; `Flip` about 60 per second from `+1A88` |

**Answers for phase 1:**
- The two switches the user sees are both the **video's 640 x 480**: one when the video mode is set, one when it is released. The main menu itself does not switch when the launcher is at the native resolution.
- **Bink never calls `ChangeDisplaySettingsA`** in this run; DXWrapper (on `SetDisplayMode`) and Direct3D 9 (on release) do.
- **The video writes straight into the locked primary surface** (no `Blt`/`Flip` to hook per frame). So phase 1 must hand the video code a primary of the emulated size (640 x 480) that is not DXWrapper's real one, and present it scaled itself, e.g. on `Unlock` of that surface from the video loop.
- **`data\devopt.ini` is not an ini file**: 20 bytes of binary, five 32-bit numbers `1, 27, 0, 1, 1` (the "blank lines" were binary bytes shown as text). No resolution in it, and the 27 differs from `LauncherConfig.ini` `GraphicsMode=39` (`Device=13`). The launcher's resolution is only known when the renderer asks for it (3840 x 2160 here, at 4.4 s, after the video). For phase 1 (launcher = native) the desktop mode is the target; how to know a lower launcher resolution before the video is a phase 2 question (decode the launcher's mode index, or keep the video at the desktop size until the renderer asks).
- The exe's display probe (4 exclusive/normal pairs on a hidden window) did not switch the monitor; to keep it that way in phase 1.
- DXWrapper's log of the same run has an access violation caught in **our renderer proxy** (`D3d7Lib.dll+2368B`) at 16:37:16.759, which DXWrapper's exception handler "patched with NOPs"; it was also there before the module existed (16:16:33 run). Not caused by the display module; to be looked at on its own.

### 6.3 Phase 1 design (2026-12-04; built: 1a in 6.4, 1b in 6.5, logo screen in 6.6)

Built on the facts of 6.2. Phase 1 is split in two so each half can be checked on its own:

- **1a: one mode per session.** The video's 640 × 480 is emulated, and its frames are scaled into a 4:3 rectangle. DXWrapper keeps presenting the way it does now (exclusive fullscreen).
- **1b: borderless.** The same picture, presented in a borderless window covering the monitor instead of exclusive fullscreen.

The launcher stays at native (3840 × 2160) throughout phase 1.

#### 1a. The video's display mode is emulated

**Which DirectDraw objects.** Only an `IDirectDraw*` object whose `SetDisplayMode` asks for a size other than the target gets emulated. That is the exe's video object (`QueryInterface` → `IDirectDraw2`, `SetDisplayMode` 640 × 480 × 16 from `+2A3E83`). Everything else passes through untouched:
- the exe's display probe (4 × `SetCooperativeLevel` only, no `SetDisplayMode`);
- the renderer (it asks for the target itself);
- every other caller.

**Target size.** The monitor's mode as saved in Windows (`EnumDisplaySettings(..., ENUM_REGISTRY_SETTINGS)`), 3840 × 2160 here. This replaces 5.2 for phase 1 (`devopt.ini` holds no resolution; 6.2).

**DirectDraw calls on an emulated object** (hooked as in phase 0, entries in DXWrapper's existing vtables, filtered by object pointer):

| Call | What the module does |
|---|---|
| `SetDisplayMode(640, 480, bpp, …)` | Records 640 × 480 × bpp as the **emulated mode**. Calls DXWrapper with the **target size** and the same bpp. DXWrapper then asks Windows for the mode the monitor is already in, which does not switch (seen for the renderer's request in 6.2). Returns DXWrapper's result. |
| `GetDisplayMode` | Reports the emulated mode. |
| `CreateSurface` (primary with back buffer) | Passes through: DXWrapper creates the real target-size flip chain. The module also creates a **private surface S**: an off-screen 640 × 480 surface in the primary's pixel format, made through the same DirectDraw object. It records primary → S. |
| `RestoreDisplayMode` | Passes through. |
| `Release` of the object | Passes through; the module forgets the object. |

**Surface calls on the emulated primary** (the real one) and its back buffer:

| Call | What the module does |
|---|---|
| `Lock` of the primary | **Locks S instead**. The video loop (`+18B5C9`) and Bink get a 640 × 480 description and S's memory and pitch, and write the frame there. |
| `Unlock` of the primary | Unlocks S, then **presents**: `Blt` from S into the real primary's centred 4:3 rectangle (DXWrapper stretches), the rest black. 4K: 2880 × 2160 at x = 480, a 4.5× stretch. |
| `GetSurfaceDesc` (new hook, slot 22) | Reports 640 × 480 (pitch as S's). |
| `Blt` colour fills, `Flip`, `GetAttachedSurface` | Pass through: whole-surface fills clear the real surfaces, so the bars start black. |
| `Release` of the primary | Releases S when the primary's last reference goes. |

**Bars.** One colour-fill `Blt` of the real primary to black before the first present, then only the 4:3 rectangle is written.

**When the video ends.** The exe releases the video object; Direct3D 9 restores the saved mode, which is the mode the monitor is in, so nothing visible changes. Under exclusive fullscreen the screen may still go black for a moment, as it leaves exclusive mode and the renderer re-enters it. 1b removes that.

**Scaling quality.** It is unknown whether DXWrapper's stretching `Blt` filters smoothly or picks the nearest pixel, and what it costs. Doing it ourselves on the CPU is too slow: about 155 million pixels a second with bilinear filtering, on one core (`SingleProcAffinity=1`, shared with the video decoder). So **step 1 of 1a measures it**: one present timed with `QueryPerformanceCounter` in the log, plus an F11 screenshot of a video frame. If it is nearest-pixel, see decision 3 below.

**Escape.** The module does not touch input. The flick out of fullscreen on skipping came from the restore switch, which no longer changes the mode.

#### 1b. Borderless

1. **The game window.** It always covers the monitor (`WS_POPUP`, the monitor's rectangle). While a video object is emulated, the module adjusts the exe's `SetWindowPos` 640 × 480 (`+2A3FAA`) and DXWrapper's `SetWindowPlacement`/`SetWindowPos` 640 × 480 (6.2) for that window to the monitor's size. These are the hooks of phase 0, now changing their arguments, for the game window only.
2. **Windowed presentation**, through one of two routes (decision 1 below):
   - **(R) recommended:** the module hooks `IDirect3D9::CreateDevice`/`IDirect3DDevice9::Reset` and sets `Windowed = TRUE` and the back-buffer size to the monitor's. This is plain Direct3D 9, independent of DXWrapper's ini and of how DXWrapper handles windows, so it fits "the module owns the display" and later gives windowed mode (phase 2) the same way.
   - **(D) the alternative:** DXWrapper's own `EnableWindowMode = 1`, `WindowModeBorder = 0` in the shipped `dxwrapper.ini`. Less code, but the user found DXWrapper's window settings unreliable for this (2026-12-04), and players' own `dxwrapper.ini` would need the lines.
3. **Alt-tab** in the menu and in play. A windowed device does not lose its surfaces; DXWrapper still thinks it is exclusive, which is to be checked in the log.
4. **Mouse confined to the game window:** DXWrapper's `EnableCursorClip = 1`, shipped since 2026-12-04 (user: it fixes the cursor wandering onto other monitors). The module does not clip the cursor itself; check in 1b that the clip still follows the borderless window and is released on alt-tab.

#### Settings during phase 1

- **`[Debug] FmvNoModeSwitch`** (name proposed), 1 = phases 1a/1b on. It ships 0 until phase 3 replaces it with `[Display] Mode`.
- `Stock=1` turns it off, like every setting that changes the picture. The replay stock test is extended to read `src/display/` too; it reads only `src/` today.
- `DisplayLog` keeps logging alongside it.

#### Tests

- **Offline** (`display_core.inc`):
  - the 4:3 rectangle for 3840 × 2160, 2560 × 1440, 1920 × 1080, 1920 × 1200, 3440 × 1440 and odd sizes (centred, even offsets, never larger than the screen);
  - emulate or pass through, for each request (probe, video, renderer, same size, bpp only);
  - surface-description rewriting.
- **Smoke test:** the fake DirectDraw gets a 640 × 480 `SetDisplayMode`. Pass: DXWrapper's side receives the target size; `Lock` of the primary returns 640 × 480 memory; `Unlock` makes one `Blt` into (480, 0)–(3360, 2160).
- **In game** (tests/README checklist):
  - intros played and skipped with Escape, main menu, load a save, quit;
  - the watcher shows **no `monitor:` change from start to quit**;
  - the video is at 4:3 in the middle, with the present time logged;
  - the game, the HUD mouse, 60 FPS and v-sync as before;
  - 1b: also alt-tab, and no black flash between the video and the menu.

#### Decisions (user, 2026-12-04)

1. **Borderless route: (R)**: the module sets `Windowed = TRUE` at `IDirect3D9::CreateDevice`/`Reset`; DXWrapper's `EnableWindowMode` is not used.
2. **Test switch: `[Debug] FmvNoModeSwitch`** (ships 0 until phase 3's `[Display] Mode`).
3. **If DXWrapper's stretch is nearest-pixel: accept it for phase 1**; smooth scaling (e.g. the video as a texture on DXWrapper's Direct3D 9 device) comes later.

### 6.4 Phase 1a built (2026-12-04; passed in game the same day)

What is in `sbm_display.asi` now, as designed in 6.3 (1a; 1b is 6.5):

- **Switches.** `[Debug] FmvNoModeSwitch=1` turns the emulation on; `DisplayLog=1` logs. With both 0 the module does nothing; with `Stock=1` it does nothing either. Without `DisplayLog` it hooks only DirectDraw (no `user32` hooks, no watcher, no log file).
- **Target.** `EnumDisplaySettings(ENUM_REGISTRY_SETTINGS)`, falling back to the current mode; logged on the first line (`FmvNoModeSwitch on (target WxH)`).
- **Emulation.** A `SetDisplayMode` (`IDirectDraw`/`2`/`4`/`7`) whose size differs from the target: DXWrapper gets the target size and refresh 0; if DXWrapper refuses, the game's own size is passed instead (the old behaviour) and the object is not emulated. `GetDisplayMode` and the primary's `GetSurfaceDesc` report the emulated size.
- **Private surface S.** Made through the same object when it creates its primary: a 640 × 480 `OFFSCREENPLAIN` surface, in whatever memory DXWrapper picks, with the pixel format copied from the primary's real description.
- **Present.** `Lock` of the primary locks S; `Unlock` unlocks S and `Blt`s it into the 4:3 rectangle (`dc_fit43`). Before the first present one colour fill clears the primary to black. Each present is timed (`QueryPerformanceCounter`); the first 5 are logged (`fmv: frame N presented: Blt 640x480 -> WxH at x,y -> hr in N us`), and the summary when the primary is released (`fmv: video primary released: N video frames presented, N failed, N us on average, N us at most`).
- **Release.** Releasing the primary releases S; releasing the object ends the emulation (a DirectDraw object takes its surfaces with it, so S cannot outlive it). S (about 600 KB at 16 bit) is the module's only allocation for the videos; Bink's buffers and the video's DirectDraw object are the game's own, freed by it as before. Seen in the 18:22 run: `fmv: video primary released` and `fmv: video DirectDraw released` right after the last video, before the menu.
- **Tests.** `display_core.inc` gains `dc_fit43`, `dc_emulate`, `dc_desc_emulate` (replay "display module core"); the smoke test drives a fake `IDirectDraw7` through `SetDisplayMode` 640 × 480, 10 `Lock`/`Unlock`, `Flip` and `Release`; the replay stock test now reads `src/display/` (`FmvNoModeSwitch` off under Stock, with a mutation check; `DisplayLog` recording only).
- **Not covered yet:** whether DXWrapper's stretch is smooth or nearest-pixel (F11 screenshot of a video frame in the in-game run), whether the video loop locks with flags the redirect does not expect, and whether the restore at the video's end flickers under exclusive fullscreen (1b).

### 6.5 Phase 1b build details (2026-12-04; built, runs clean)

Facts from DXWrapper's log of 2026-12-04 17:10: DXWrapper loads the system `d3d9.dll` **before** it loads plugins, and calls `Direct3DCreate9` after; the probe devices are already windowed (`8320x2160`, format `UNKNOWN`, swap effect copy); the game's devices ask for exclusive fullscreen (`3840x2160`, `X8R8G8B8`, swap effect discard, the game window).

- **Switch:** the same `[Debug] FmvNoModeSwitch=1` (decision 2: it covers 1a and 1b).
- **Hooks:** `d3d9.dll!Direct3DCreate9` and `Direct3DCreate9Ex`, hot-patched at start-up (d3d9 is already loaded then). Each `IDirect3D9` they return gets `CreateDevice` (slot 16; `CreateDeviceEx`, slot 20, only for objects from `Direct3DCreate9Ex`) patched in its vtable; each device made gets `Reset` (slot 16; `ResetEx`, slot 132, for Ex devices).
- **Only fullscreen requests change** (`Windowed = 0`); windowed ones (the probes) pass through. The change: `Windowed = 1`, `FullScreen_RefreshRateInHz = 0`, a presentation interval other than default / one / immediate becomes one (v-sync through the desktop compositor), and for the Ex calls the fullscreen display mode is dropped (NULL). Size, format, swap effect and the window stay as DXWrapper asked.
- **The window:** before the device is made, the device window (or the focus window) loses any border and caption and is placed on the adapter's monitor (`GetAdapterMonitor`, slot 15; fallback: the monitor nearest the window), covering it exactly. DXWrapper and the exe already size it to the target in 1a, so the plan's "adjust the 640x480 `SetWindowPos`" step is not needed.
- **If Direct3D 9 refuses the windowed device** (or `Reset`), the module calls it again with DXWrapper's own parameters: exclusive fullscreen as before, logged (`borderless: refused ... exclusive as before`).
- **Log:** one line per changed request (`borderless: CreateDevice ... fullscreen -> windowed on monitor (x,y)-(x,y) -> hr`) and per `Reset`.
- **Mouse:** DXWrapper's `EnableCursorClip = 1` keeps it on the game's monitor (section 6.3, 1b item 4).
- **Tests:** offline, the present-parameters rewrite and the border removal; smoke, a fake `IDirect3D9` and device through `CreateDevice` (fullscreen → windowed, windowed untouched, refusal → retried as asked) and `Reset`.
- **Smoke-test note:** the test program is not DPI aware, so it sees the 4K monitor as 2560x1440 (150 % scaling); in the game DXWrapper makes the process per-monitor DPI aware (`ConfigureDpiAwareness = 5`), so the window gets the real 3840x2160.
- **In game:** no black flash between the video and the menu; alt-tab out and back in the menu and in play; the mouse stays on the game's monitor; 60 FPS, v-sync and smoothness on the 144 Hz monitor (compositor) as before.

### 6.6 The logo screen after the videos (2026-12-04; done with the third step; fourth and fifth reverted)

**Seen (user, first 1b run):** after the videos, the Soulbringer logo shows small in the top left corner for under a second, then the screen is black until the main menu. With `FmvNoModeSwitch=0` the logo fills the screen until the menu.

**How the game draws it** (exe `+18A10E`, read from the disassembly): after the last video it sets the window to `WS_POPUP`, places it over the screen (`SetWindowPos` at `+18A1E9`), loads a bitmap with `LoadImageA` (`LR_LOADFROMFILE | LR_CREATEDIBSECTION`), and draws it on the window with GDI: `StretchBlt(GetDC(window), 0, 0, W, H, bitmap, 0, 0, bmW, bmH, SRCCOPY)` at `+18A2C9`, where W x H is the game's screen-size record (`[0x3673710]`). That record holds the video's 640 x 480. With the real mode switch the monitor was then at 640 x 480, so the logo filled it; with 1a the monitor stays at 3840 x 2160, so the logo lands in the top left corner. Then the renderer's Direct3D 9 device is made: with 1b it is a windowed swap chain on the same window, which covers the GDI picture with its own (black) frames until the menu draws.

**Fix (in the module, behind `FmvNoModeSwitch`):**
1. **Placement:** the exe's `GDI32!StretchBlt` import is hooked. A call from the exe that draws to (0,0) at the emulated video size on the game window is redrawn into the window's 4:3 rectangle (`dc_fit43` of its client area), the rest black, with GDI's smooth (`HALFTONE`) stretching. The module keeps its own copy of the bitmap.
2. **Hold until the menu:** while the copy is held, the game window's windowed devices (1b) get `Present` (slot 17) hooked: before each present the back buffer is sampled (an 8 x 8 grid through `IDirect3DSurface9::GetDC`); while every sample is black, the logo is drawn into it (4:3, black bars); the first frame with anything drawn ends the hold for good (also after 60 s). Right after the renderer's device is made, the module presents the logo once, so there is no black gap before the first present.
3. With 1b refused (exclusive fullscreen), only step 1 applies.

**Built (2026-12-04):** as above; smoke test: the exe's `StretchBlt` import hooked, a 640x480 draw redrawn 4:3 in a larger window, `Present` hooked and passed through. The back-buffer part (`GetDC` on DXWrapper's back buffer, the black test) is only checked in game.

**First run of the fix (2026-12-04 17:43):** the logo was placed right (4:3) but went black at once. The log: `IDirect3DSurface9::GetDC` on DXWrapper's back buffer fails, and the hooked device `Present` was never called (DXWrapper presents some other way); worse, the module's one extra `Present` right after the device was made showed a black frame. The renderer's first `Flip` came 0.8 s after its device.

**Second fix (built 2026-12-04), replacing step 2 and the one-shot present:** an **overlay window**. When the logo is drawn, the module opens its own window over the game window: topmost, click-through (`WS_EX_TRANSPARENT`, `HTTRANSPARENT`), never activated (`WS_EX_NOACTIVATE`, `MA_NOACTIVATE`), not in the taskbar (`WS_EX_TOOLWINDOW`), painting the logo 4:3 with black bars. It is raised again after DXWrapper makes the renderer's device (DXWrapper changes the game window's z-order then). It is released at the first renderer `Flip` whose back buffer has anything drawn (an 8 x 8 grid read with `Lock`; a back buffer that cannot be read counts as drawn), or after 60 s; release hides it at once and closes it on its own thread. No Direct3D 9 calls are involved, so DXWrapper's way of presenting does not matter.

**Second run (17:49):** the logo stayed 1.8 s and was released on the menu's first drawn frame (the renderer's first `Flip` was still black), but the hand-over flickered once (user): the overlay goes the moment the menu frame is handed to DXWrapper, before that frame is on screen.

**Third fix (user's choice, 2026-12-04): the logo inside DXWrapper's picture.** The overlay only bridges the time before the renderer shows anything:
1. From the renderer's first `Flip` on, while the hold lasts, the module writes the logo into the renderer's back buffer before the `Flip` (`Lock`, then rows copied from a 4:3 copy of the logo made once with GDI `HALFTONE` scaling into a 32-bit DIB; the bars black). DXWrapper shows it like any game frame.
2. After 3 such frames are flipped, the overlay is closed: the frames under it already show the same logo, so its going cannot be seen.
3. The game's own frames take over at the first frame with anything drawn, but not before 6 logo frames (about 0.1 s): those first ones are overwritten with the logo so the overlay can never leave over a menu frame. From then on the change from logo to menu is an ordinary frame change in one picture.
4. Only for a 32-bit back buffer (the renderer's, 3840x2160x32); otherwise, or if the back buffer cannot be locked, the overlay is released as in the second fix. 60 s at most.

**Third run (17:59, process 7476):** much better (user), but a very brief flicker just before the menu. The game drew from the renderer's 2nd frame on; the logo covered 6 frames and the game's 7th took over. The main log shows the menu building up over its first frames: menu at frame 1, the screen stable only at frame 9 (12 UI parts). So frames 7-8 were a half-built menu: that is the flicker.

**Fourth step (user's idea, 2026-12-04): keep the logo until the menu is ready.** The game cannot draw behind the logo (its menu covers the whole screen), so the module keeps showing the logo in place of the game's frames until the menu has stopped changing: each game frame is sampled on a 16 x 16 grid before it is overwritten; the logo stays until 4 frames in a row sample the same (the menu is complete and still), at most 1 s after the game's first drawn frame. Then the complete menu replaces the logo in one frame. Built the same day (smoke and replay pass; installed, SHA-1 156f83e9871c); the end line now says which rule ended it: `the game's picture is complete: 4 frames alike, N frame(s) after its first drawn one`, or `1 s after the game's first drawn frame`.

**Fourth run (18:07, process 24212): flicker still there.** The logo held until frame 7 as before: the menu's sampled picture never changed after its first frame, and the main log's `stable ... frame 9` is the UI fingerprint unchanged for 8 frames from frame 1. So the menu is complete from its first frame, and the earlier reading (a half-built menu in frames 7-8) was wrong. What is left near the menu is the overlay closing 3 logo frames (about 35 ms) after the first one was written. A windowed Direct3D 9 present reaches the screen through the desktop compositor a frame or more later, so the window under the overlay can still show its previous (black) picture when the overlay goes. **Fifth step:** the overlay stays until 12 logo frames (about 200 ms) have been written under it, and the logo stays in the game's frames for at least 18; the rest is unchanged. Installed, SHA-1 706c21d2e19d. If the flicker remains, its cause is the logo-to-menu change itself, not the overlay.

**Decision (user, 2026-12-04): fourth and fifth steps reverted, the third step stays.** The remaining one-frame flicker is a minor nitpick; the main menu must appear at once, together with its music, so the logo is not held longer. Installed, SHA-1 5a0fe1887b5a. Not to be reworked unless the user asks.

**Memory freed (user, 2026-12-04).** Once the game's frames take over and the overlay window is destroyed, the next renderer `Flip` frees our two copies of the logo (the 4:3 scaled 32-bit copy, about 25 MB at 4K, and the copy of the exe's bitmap, about 1 MB); log line `logo: our copies of the logo freed (about N KB)`, exit summary `logo shown, released and freed`. Freed on the renderer's thread, the only one that used the scaled copy; the overlay's own thread may paint from the bitmap copy until it is destroyed, hence the wait. If the exe draws the logo again, a new copy is made. Whether the exe frees its own bitmap (`LoadImageA`) is not examined. Installed, SHA-1 180324863f49; works in game (run 18:22: about 25215 KB freed one frame after the takeover).

**Check:** the logo fills the 4:3 rectangle from the end of the videos until the menu appears; the log has `logo: ...` lines (placement, frames held, the frame that ended the hold).

### 6.7 Phase 2 design (2026-12-04; designed, decisions taken; next: the 2a run)

Goal (section 3): windowed, borderless and exclusive fullscreen, each at the launcher's resolution, including one below the monitor's (e.g. 1920 × 1080 on the 3840 × 2160 test monitor), with no monitor switch except the one exclusive mode needs. Phase 1 covers borderless at native only.

**Facts it builds on:**
- The launcher's resolution is first known when the renderer calls `SetDisplayMode` (`D3d7Lib_orig.dll+13BE`, after the videos and the logo; 6.2). `devopt.ini` holds five numbers (`1, 27, 0, 1, 1`), no size.
- DXWrapper carries a `SetDisplayMode` out by calling `ChangeDisplaySettingsExA` itself (`dxwrapper.dll+181633`, 6.2), then makes a Direct3D 9 device of that size. Our 1b hook turns that device windowed. A device's back buffer may be smaller than its window: Direct3D 9 then stretches it at `Present`.
- The game's cursor comes from DirectInput movement when `[0x213CB3C]` is set (added to the last position and clamped to the game's screen, DEVLOG "Cursor"), otherwise from `GetCursorPos` minus the window origin. Only the second depends on the window's scale.
- The module's `user32` hooks are installed only with `DisplayLog=1` today (6.4).

**2a. A look first, no build.** One run with the current build, `FmvNoModeSwitch=1`, `DisplayLog=1`, and the launcher set to 1920 × 1080. The log answers:
- what DXWrapper does with the renderer's 1080p request: its `ChangeDisplaySettingsExA` (the monitor switch phase 2 must stop), its window calls, the device's back-buffer size;
- whether our borderless device then shows the 1080p picture stretched over the whole monitor already;
- whether `devopt.ini`'s second number changes with the launcher's choice (if it is an index into the renderer's mode list, the size could be known before the videos);
- the mouse in the menu and in play (does the cursor still match what is under it?).

**2b. Borderless below native.**
- **No monitor switch:** while the mode is on, a `ChangeDisplaySettingsEx` from DXWrapper for the game is answered "done" without changing anything (logged). The `user32` hooks are then installed whenever the mode is on, not only for the log.
- **The window stays over the whole monitor:** `SetWindowPos`, `MoveWindow` and `SetWindowPlacement` for the game window are corrected to the monitor's rectangle (DXWrapper sizes it to the mode, 6.2).
- **Scaling:** the back buffer stays at the launcher's size; the device's `Present` (slot 17) gets a destination rectangle: the largest one of the launcher's aspect that fits the monitor, centred, the rest black. Same aspect as the monitor (1080p on 4K): the whole monitor, 2 × exactly. Filtering is Direct3D 9's own (usually smooth).
- **Videos:** unchanged (1a, at the monitor's size): they never depend on the launcher's resolution here.

**2c. Windowed.**
- **The window:** border and caption, no maximise or resize (decision W3), client area = the launcher's resolution, centred on the monitor's work area (the screen minus the taskbar).
- **When it does not fit** (e.g. 3840 × 2160 on a 3840 × 2160 desktop): the client area is scaled down to the largest size of the same aspect that fits the work area; the game still draws at the launcher's size and `Present` scales it down (as 2b).
- **Before the renderer asks** (videos, logo): the size is not known yet. Decision W1.
- **Mouse:** `EnableCursorClip` keeps the OS cursor in the window while it has focus (DXWrapper, as now); releasing it on alt-tab is to check. If the game ever uses the `GetCursorPos` path, coordinates are mapped by the module from the window's client area to the game's size.
- Moving the window to another monitor: allowed; the window keeps its pixel size (`WM_DPICHANGED` ignored, 5.6).

**2d. Exclusive fullscreen.**
- The game's devices are left exclusive (the 1b change is off); videos stay emulated (1a) at the monitor's size, so there is no switch for them.
- The one switch: at the renderer's request, if the launcher's resolution differs from the monitor's (inherent to exclusive mode). None if they match.
- **Logo screen:** the overlay window is not used (a topmost window over an exclusive device can make it lose fullscreen); the logo is still written into the renderer's frames (6.6), or the game's own GDI drawing is left alone if that already shows it (to check).
- Alt-tab: DXWrapper restores the device (`Reset`); Windows puts the desktop mode back while the game is out, which exclusive mode always does.

**Test switch during phase 2:** `[Debug] DisplayMode` = `0` borderless (phase 1, default), `1` windowed, `2` exclusive, read only with `FmvNoModeSwitch=1`; off under `Stock=1`. Phase 3 turns both into `[Display] Mode`.

**Order:** 2a (a run), 2b, 2c, 2d; each built, tested offline and by smoke, then run by the user, like phase 1.

**Tests:**
- Offline (`display_core.inc`): the destination rectangle for each launcher/monitor pair (1080p/4K, 1280 × 1024/4K, 1024 × 768/1080p, 4K/4K); the windowed client size and position for each launcher size and work area, including too big; which `ChangeDisplaySettingsEx` calls are answered without a switch.
- Smoke: a fake device's `Present` gets the rectangle; a fake `ChangeDisplaySettingsExA` from "DXWrapper" changes nothing; window calls for the game window corrected.
- In game, in each mode: launcher at native and at 1920 × 1080 (and one 4:3 size such as 1280 × 960 or 1024 × 768); intros and Escape; logo; menu; load a save; play; alt-tab; the mouse over the HUD and in the world; quit. The watcher shows no `monitor:` change, except exactly one in exclusive mode at a lower resolution.

**Decisions for the user:**
- **W1, the windowed window before the renderer asks:** (a) the size remembered from the last session (a small file under `SoulbringerModern\`; first start: a 4:3 window of two thirds of the work area's height), recommended: usually no visible jump; (b) always that fixed size, then resized when the renderer asks: a jump once per start; (c) decode `devopt.ini`'s number, only if 2a shows it is the mode index.
- **W2, a launcher aspect different from the monitor's** (e.g. 1280 × 1024 or 1024 × 768 on 16:9) in borderless and exclusive's scaled cases: (a) black bars, the picture undistorted, recommended; (b) stretched to fill.
- **W3, windowed resizing:** (a) fixed size, recommended for now; (b) resizable, the picture scaled into the window (more work, later).
- **W4, the test switch** `[Debug] DisplayMode` 0/1/2 as above.

**Decided (user, 2026-12-04):** W1 (a) remember the last session's size; W2 (a) black bars; W3 (a) fixed size; W4 `[Debug] DisplayMode` 0/1/2. If 2a shows `devopt.ini`'s number is the mode index, that can still replace the remembered size later (asked then).

### 6.8 Phase 2a results and 2b build (2026-12-04)

**2a run (2026-12-04 20:45, process 26848; launcher at 1920 x 1080, `FmvNoModeSwitch=1`).** User: the videos and the logo screen fine; at the main menu the whole picture shrank into the top left corner. The log:
- **No monitor switch.** The renderer's `SetDisplayMode 1920x1080x32` (`D3d7Lib_orig.dll`'s `IDirectDraw7` `038E1050`, created by `DirectDrawCreateEx` from `D3d7Lib_orig.dll+12BF`) was taken by the 1a code like a video's: `fmv: 1920x1080x32 emulated`, DXWrapper asked for 3840x2160. DXWrapper's only `ChangeDisplaySettingsExA` (from `dxwrapper.dll+181633`) asked for 3840x2160x32 at 144 Hz, the mode the monitor was already in; the watcher logged no `monitor:` change.
- **Why the corner:** the game's device was 3840x2160 (made windowed as in 1b) while the renderer drew 1920x1080 into it; 1a also put a private 1920x1080 surface in place of the renderer's primary. So 1a must leave the renderer alone: only the exe's video modes are emulated.
- **Window calls:** DXWrapper's `SetWindowPlacement`/`SetWindowPos` (`dxwrapper.dll+19915`, `+19A51`, `+129CF9`, `+19058`) sized the window to the mode it set (3840x2160 here); our 1b `SetWindowPos` then kept it over the monitor.
- **`devopt.ini`:** still `1, 27, 0, 1, 1`; the file was last written 2026-12-02, so the launcher does not keep its resolution there. W1 (remembered size) stands. (The launcher's own log shows its `OpenMode` struct with `0x27` in it: not followed further.)
- **Mouse:** the game's cursor comes from DirectInput movement in the menu too (clicks logged `os+di`, game cursor and Windows cursor apart by 16 px with the picture unscaled); no mapping needed so far.
- **Frame captures** (`AutoCapture`) are text dumps of the draw calls (4 in this run, all `screen 1920 x 1080`); images only with F11, which saves the game's own frame (it would not show the corner).

**2b built (2026-12-04; same switch `FmvNoModeSwitch=1`, borderless only; `[Debug] DisplayMode` comes with 2c):**
- **The renderer is not emulated:** the IDirectDraw objects `D3d7Lib_orig.dll` creates (`DirectDrawCreateEx` through `patch.dll`, already hooked) are recorded; their `SetDisplayMode` passes to DXWrapper at the asked size. Below the monitor's size: `below native: the renderer ... asks for WxH...`; at the monitor's size: off again.
- **No monitor switch:** with the switch on, every `ChangeDisplaySettings(Ex)A/W` that sets a width and height other than the monitor's saved mode is answered `DISP_CHANGE_SUCCESSFUL` without being called (`... held: answered done`); null DEVMODEs (back to the saved mode) and same-size calls pass (`dc_cds_hold`). These four hooks and `SetWindowPos`/`MoveWindow`/`SetWindowPlacement` are now installed whenever `FmvNoModeSwitch=1`, not only with `DisplayLog=1`.
- **Window kept over the monitor:** while below native, a size given to a window that a made-windowed device presents to (`SetWindowPos` without `NOSIZE`, `MoveWindow`, `SetWindowPlacement`'s normal rectangle) is replaced by the monitor's rectangle (`... kept over the monitor`, first 30 logged).
- **Scaling:** the back buffer stays at the launcher's size; Direct3D 9's windowed `Present` stretches it over the whole client area by itself (1080p on 4K: exactly 2x). Another aspect (W2): the device's `Present` (vtable slot 17, now hooked) gets the centred rectangle of the picture's aspect (`dc_fit_aspect`) and the bars are painted black with GDI each frame. **Risk:** the 6.6 logs showed `IDirect3DDevice9::Present` never called (DXWrapper presents another way, probably its swap chain); then another aspect fills the monitor stretched instead of with bars. The exit line `... N present(s)` shows it; 16:9 on 16:9 does not need the hook.
- **Videos and logo:** unchanged (1a at the monitor's size; the logo is written into the renderer's back buffer at whatever size it has).
- **Tests:** `dc_fit_aspect` (7 launcher/monitor pairs) and `dc_cds_hold` in the core test; the smoke test makes a fake renderer `IDirectDraw7` (kind 207) ask for 1024x768x32 (passed, not emulated), a 1024x768 `ChangeDisplaySettingsExA` with `CDS_TEST` (held), a `SetWindowPos` of the game window (kept over the monitor), the device's `Present` (rectangle), then back to the monitor's size. Smoke and replay pass.

**2b runs (2026-12-04 21:00, 21:02 (16 min of play), 21:18; processes 2612, 24492, 27272; launcher at 1920 x 1080): pass.** User: "looked pretty good" at 1080p, alt-tab fine, the cursor lined up reasonably well. Each log: `below native: the renderer ... asks for 1920x1080x32`, DXWrapper's `ChangeDisplaySettingsExA 1920x1080x32 144 Hz ... held` (`dxwrapper.dll+181633`), its `SetWindowPlacement` (`+19915`) and `SetWindowPos` (`+19A51`) at 1920x1080 kept over the monitor, the game's device `[1920x1080 ...]` made windowed over (0,0)-(3840,2160); no monitor change; 2 devices windowed, 0 refused; logo shown and freed. **`0 present(s)`**: the device's `Present` hook is never called (as in 6.6), so the black-bar path for another aspect (W2) does not work yet; DXWrapper presents another way (its swap chain or a `PresentEx`), to find when a 4:3 or 5:4 launcher size is tested. Clicks: the game's cursor (DirectInput) and the Windows cursor stay within a few pixels of each other in 1080p units, so the Windows cursor is held inside a 1920 x 1080 area (probably DXWrapper's `EnableCursorClip` clipping to the mode's size); harmless while the game draws its own cursor. **Native after 2b (21:27, process 27576): pass** (user: working fine; videos emulated, the game's device 3840x2160 made windowed, `below native: not used`, nothing held, no monitor change). Lower resolutions for the rest of the mod (HUD, text, textures) belong to the deferred resolution pass (ROADMAP "Later"); the user's testing so far was at 4K.

**2c built (2026-12-04; `FmvNoModeSwitch=1` + `[Debug] DisplayMode=1`):**
- **Test switch (W4):** `[Debug] DisplayMode` read only with `FmvNoModeSwitch=1`: 0 borderless (default), 1 windowed, 2 exclusive (not built: logs it and uses borderless). Shipped as `DisplayMode=0` in `[Debug]`; classified for `Stock` as following a feature (FmvNoModeSwitch is off under Stock).
- **The window (W3, fixed):** at each device made windowed, the game window gets `dc_windowed_style` (caption, system menu, minimise box; no popup, sizing frame or maximise box) and is placed by `dc_window_place`: client area = the picture's size, centred in its monitor's work area; if the whole window does not fit, the client is the largest of the picture's aspect that fits (Direct3D 9 then scales the back buffer down). The frame comes from `AdjustWindowRectExForDpi` (the window's DPI) or `AdjustWindowRectEx`.
- **Before the renderer asks (W1):** the picture size is read from `SoulbringerModern\window_size.txt` (`<w>x<h>`), else 4:3 at two thirds of the work area's height (`dc_window_default`). The videos' emulated mode is drawn at that window's client size: DXWrapper is asked for it in place of the monitor (`g_vw`/`g_vh`), its display change of that size held as in 2b, so the 4:3 video and the logo fit the window.
- **When the renderer asks:** its size is passed to DXWrapper (as in 2b), the window's client follows it, and the size is written to `window_size.txt` if it changed (`windowed: the renderer ... saved`).
- **Window calls:** for the game window, a `SetWindowPos`/`MoveWindow`/`SetWindowPlacement` with a size other than the window's own is replaced by the window's centred place (`windowed: ... kept at the window's place`); calls with the window's own size pass, so the player can move it.
- **Logo overlay** now covers the game window's client area (not the caption).
- **Logging only:** `ClipCursor` and `SetCursorPos` with their callers (does DXWrapper's `EnableCursorClip` keep the Windows cursor in the window; does anything move it).
- Not handled yet: moving the window to a monitor with another DPI (`WM_DPICHANGED`, 5.6); the Windows cursor vs the game's DirectInput cursor in a window that is not 1:1.
- **Tests:** core: `dc_windowed_style`, `dc_window_place` (1080p on a 4K work area, native 4K scaled down, a monitor left of the primary), `dc_parse_size`, `dc_window_default`. Smoke: a second run with `DisplayMode=1` and a remembered 800x600 (video asked at 800x600, window with caption and an 800x600 client, the renderer's 1024x768 resizes and saves it, a `SetWindowPos` at 0,0 1024x768 corrected, a move with the window's own size allowed). Smoke ALL PASSED (borderless and windowed), replay ALL PASSED. Installed (SHA-1 `afbbcfd57111`); the test folder's `SoulbringerModern.ini` now has `DisplayMode=1`.

**First 2c runs (2026-12-04 21:40-21:44, four starts; user):** the video stretched without bars, the logo shown briefly then black, the title bar's minimise/close buttons hard to reach. Causes (DEVLOG): (1) with the remembered 3840x2160 the client was 3662x2060, not a mode of the monitor: DXWrapper refused it for the video (`80004001`), the game's 640x480 went through and was stretched over the window; (2) with no emulated video size the logo hook never fired; (3) the game calls `SetCursorPos` with its own cursor's position as screen coordinates (no window offset; about a million calls a minute), and DXWrapper's `EnableCursorClip` clips with rectangles from the mode size at the screen's origin or the window's old size. Also: the exe sets the game window's style to `WS_POPUP` when it shows the logo (`+18A1AB`), dropping the caption.

**Fixes (2026-12-04; user's decision: the cursor locked in the window while playing):**
- **Video:** DXWrapper is asked for the monitor's own mode (always one it has); the video's 4:3 rectangle is computed in the client area and mapped into the back buffer (`dc_map_rect`), so it is 4:3 with bars in the window whatever the window's size. The logo works again with it.
- **Style:** `SetWindowLongA/W(GWL_STYLE)` on the game window is turned into the windowed style (`windowed: SetWindowLong ... kept windowed`); these hooks are now installed whenever `FmvNoModeSwitch=1`.
- **Cursor locked:** while the game window is in front and not minimised, the Windows cursor is clipped to its client area (a 100 ms keeper thread, so it also works without DXWrapper's `EnableCursorClip`), and DXWrapper's own `ClipCursor` rectangles are replaced by the client area (none when the game is not in front); freed when the game is not in front. The game's `SetCursorPos` (calls from the exe only) is mapped from its picture's pixels into the client area (`dc_cursor_to_screen`: offset, scale, kept inside); not in front, it is ignored. The title bar is reached with alt-tab or the Windows key.
- **Log:** the watcher logs the game window's real place, client area and style whenever they change (`window:` lines); the exit line counts style changes kept, clips set and replaced, `SetCursorPos` mapped.
- Tests: core `dc_map_rect`, `dc_cursor_to_screen`; smoke's windowed run checks the monitor-size video request and the style guard. Smoke and replay ALL PASSED. Installed (SHA-1 `78f0fb28d1ee`); `window_size.txt` left at 3840x2160 so the next run repeats the failing case.

**Second 2c runs (2026-12-04 21:54-21:59; user):** the video 4:3 with bars, the logo shown, the menu right; but the window jumped while the videos and the logo played (its client at the screen's 0,0, title bar above the screen), and the minimise/close buttons still could not be reached. Causes (DEVLOG): (1) a move made inside the window's procedure (DXWrapper subclasses the game window and places a window it believes fullscreen with its client at 0,0), not by a `SetWindowPos` call we see; (2) clicking the title bar to come back puts the game in front, which locked the cursor at once.

**Fixes (2026-12-04):**
- **Window place:** the game window's procedure is wrapped once per window (`win_subclass`, over DXWrapper's). After the earlier procedures, `WM_WINDOWPOSCHANGING` is put back to the window's place (`windowed: a move of the game window ... put back at`), and `WM_WINDOWPOSCHANGED` moves it back once if a procedure wrapped over ours changed it after us. The player's own drags (`WM_ENTERSIZEMOVE` .. `WM_EXITSIZEMOVE`) pass and are remembered for the rest of the session (`windowed: the player moved the window to ...: kept there`); minimising passes. Every place the module sizes the window uses that place (`win_want`). A move by a program with the window's own size is no longer allowed.
- **Cursor locked after a click:** the lock starts at game start; once the game has been out of front for 0.3 s the cursor is free until a left click inside the game picture (`windowed: cursor free until a click in the game picture`, `... locked again (a click in the game picture at x,y)`). Coming back by the title bar or the taskbar leaves it free, so the title bar's buttons can be used; the game's `SetCursorPos` is ignored and DXWrapper's clips are replaced by none while free. The keeper checks every 15 ms.
- Exit line: hidden moves put back, clicks that locked again. Smoke: a program's move put back, a drag kept, a later move put back to the dragged place. Smoke and replay ALL PASSED. SHA-1 `cb9765784e91`.

**Third 2c run (2026-12-04 22:15, process 17340; user: "much better"):** the window jump caught twice during the videos and put back; the Windows key freed the cursor at once, and it stayed free until a click in the picture (two such clicks). Still hard to use the title bar: the Windows pointer was invisible over it (user), also with DXWrapper's `EnableCursorClip = 0` (the user's test). Cause: the game hides the Windows pointer for its whole window (its display count, per thread) and draws its own in the picture.

**Fix (2026-12-04):** in the wrapped window procedure, `WM_SETCURSOR` over the title bar or frame (any hit test but `HTCLIENT`, not minimised) raises the game thread's display count to exactly 0 and sets the arrow; back over the picture (`HTCLIENT`) it is lowered by as much as it was raised, so the game's own pointer handling is unchanged in the picture. Log: `windowed: the Windows pointer shown over the window's frame (hit test N; ...)` (first five), exit line count. Smoke checks the count raised over the caption and back to the game's value over the client. Smoke and replay ALL PASSED. SHA-1 `c53bff7671ed`.

**Fourth 2c run (2026-12-04 22:24, process 6016; user: "a little better"):** the minimise button could be used; restored, the window came back on the second monitor (left of the main one). Log: restored, DXWrapper's procedure asked for (-3,-37) 3846x2186; we put it back at (-2492,314)-(-69,1714), centred on the other monitor, because the window was still at its minimised place (-32000,-32000) and the monitor nearest to that is the leftmost. Also: the pointer counter stayed 0 because the game's display count was not below 0 (the game hides the pointer by its own `WM_SETCURSOR`, which ours now answers first).

**Fix (2026-12-04):** `win_place` remembers the monitor the window was last on while not minimised and uses it while the window is minimised or still at -32000,-32000. The pointer counter counts each time the pointer comes onto the frame. Smoke: minimise and restore come back at the player's place. Smoke and replay ALL PASSED. SHA-1 `c179b7306432`.

**Fifth 2c runs (2026-12-04 22:28, process 21452; 22:29, process 19460; build `c179b7306432`): pass.** 22:28: minimised at 22:28:47, restored at 22:28:49 back at (86,0)-(3754,2100) on the main monitor (DXWrapper's restore request (-3,-37) 3846x2186 put back); the cursor freed at alt-tab and locked again by clicks in the picture; the pointer shown over the frame four times. 22:29: the pointer shown over the title bar, the window closed by its close button. The window jump during the videos and logo put back in both runs. Not yet tried: dragging the window (the `player moved` line has not appeared in any run).

**Drag run (2026-12-04 22:32, process 2468; launcher at 1024x768, window (1405,646)-(2435,1454); user: the window went wonky while dragged):** during the drag the window jumped to (-3,-37) (its client at the screen's 0,0) and that corner was remembered as the player's place (`the player moved the window to -3,-37`). Cause: DXWrapper's window procedure snaps the window during the drag too, and ours left drags alone.

**Fix (2026-12-04):** while the player drags (between `WM_ENTERSIZEMOVE` and `WM_EXITSIZEMOVE`), the place Windows proposes in `WM_WINDOWPOSCHANGING`, `WM_MOVING` and `WM_SIZING` is given back after the earlier procedures (`windowed: during the player's drag ... given back`; exit line count). Smoke: a stand-in for DXWrapper's procedure under ours snaps the window to (-3,-37) during the drag; the drag still ends at the player's place. Smoke and replay ALL PASSED. SHA-1 `bcbb8bf82050`.

**Runs 2026-12-04 22:37-22:39 (processes 21916, 11688, 24712; build `bcbb8bf82050`):** the drag works (DXWrapper's snaps given back, e.g. `1081,505 ... changed to -3,-37 ... given back`). The user then saw the videos play at the wrong window size: the launcher was set to 1680x1050 and then 3840x2160, and each start played its videos in the window remembered from the start before (1024x768, then 1680x1050), as W1 does; the window changed size when the renderer asked. Every video was 4:3 inside the window it had.

**The launcher's choice (found 2026-12-04):** GOG's launcher keeps it in `%APPDATA%\GOG\SoulBringer\LauncherConfig.ini` `[Launcher]` `Device` and `GraphicsMode`, an index into the renderer's mode list (the launcher's test `OpenMode` call carries the same number). Seen: `GraphicsMode` 24 = 1024x768, 30 = 1680x1050, 39 = 3840x2160 (Device 13). The order of the list could not be matched to Windows' own mode list, so the index is not decoded.

**Built (user's decision: learn it):** at start (windowed only) the module reads `Device` and `GraphicsMode`; `SoulbringerModern\window_modes.txt` holds learned pairs, one per line `<Device> <GraphicsMode> <w>x<h>` (`dc_modes_find`/`dc_modes_set`, at most 64 lines). A choice seen before sets the window's size before the videos (`windowed: the launcher's choice (Device 13, GraphicsMode 39) is 3840x2160 (learned before): the window takes that size`); otherwise the remembered size (W1) until the renderer asks, which then learns it (`windowed: learned: ...`). No LauncherConfig.ini (e.g. another store's install): W1 as before. Stock: the two `[Launcher]` keys are listed as read only in windowed mode. Tests: core (find, add, replace, bad lines, full); smoke runs the windowed start twice with a stand-in LauncherConfig.ini (first start learns 13/24 = 1024x768, the second takes it over a remembered 800x600). Smoke and replay ALL PASSED. Installed SHA-1 `f0353510b72d`; the test folder's `window_modes.txt` seeded with the three pairs above.

**Learning run (2026-12-04 22:49-22:50, four starts; user: "a bit better", fine to continue):** the known 4K choice (39) opened at 3840x2160 before the videos; 1920x1440 (33), 1600x900 (28) and 1920x1080 (32) were each learned on their first start. 2c is done for now.

**2d built (2026-12-04), `[Debug] DisplayMode=2`:** the game's fullscreen devices are left exclusive (`exclusive: CreateDevice ... left exclusive fullscreen`); the videos stay emulated (1a) at the monitor's own mode, so they switch nothing; display changes are no longer held, so the renderer's resolution goes through (one monitor switch when it is not the monitor's; `exclusive: the renderer ... asks for WxH ...`); the logo is redrawn 4:3 and written into the renderer's frames as before, but without the overlay window (a topmost window over an exclusive device could make it lose fullscreen); no window placement and no cursor handling (DXWrapper's own). Exit line `exclusive: N device(s) left exclusive fullscreen; the renderer asked WxH (...); logo ...`. Smoke: a third run with `DisplayMode=2` (device left exclusive, Reset untouched, logo into the frames without an overlay, the renderer's 1024x768 not emulated and its display change not held). Smoke ALL PASSED (borderless, windowed and exclusive), replay ALL PASSED. Installed SHA-1 `9602d2517487`; the test folder's `SoulbringerModern.ini` now has `DisplayMode=2`.

**2d runs (2026-12-04, launcher at 3840x2160, the monitor's own mode):**

| Time (pid) | Settings | Result |
|---|---|---|
| 23:04:15 (15324) | as installed | clean: videos 4:3, no `monitor:` change (DXWrapper's `ChangeDisplaySettingsExA` 3840x2160 flags 4 at the video is the monitor's own mode), menu and game fill the screen, quit fine |
| 23:05:36 (20428) | as installed | the first alt-tab and return fine; **the second return ends the game**: DXWrapper logs "Reset failed because device is still lost!", then an access violation in `dxwrapper.dll` (caught by `HandleExceptions=1`), a message box, the game quits (KNOWN_CRASHES #3) |
| 23:09:45 (27236) | DirectInput 8 keys of `dxwrapper.ini` off (user) | the same #3 at the second return: not DirectInput |

So in exclusive mode the module's part works (devices left fullscreen, no switch at the monitor's own mode); DXWrapper's own restore after alt-tab (device lost -> `Reset`) fails the second time. Not tried yet: the launcher at 1920x1080 in exclusive mode (one switch expected).

Separately, crash #4 (`dinput8.dll+0x20DD9` at quit, 7 of about 58 display runs today, every mode, among them the 23:03 borderless run, pid 14072) was recorded; the test folder had DXWrapper's DirectInput 8 wrapper on (`Dinputto8=1`, `EnableDinput8Wrapper=1`; shipped 0). With those off it is not yet tested.

**Next (user's choice):** a fix for #3, e.g. the module retrying the device's `Reset` itself until the device is no longer lost (or holding DXWrapper's reset until `TestCooperativeLevel` says it can be reset); then the 1920x1080 exclusive run, a #4 check (quit several times with the DirectInput 8 keys off), and phase 3.

**Decided after the test (user, 2026-12-04): exclusive fullscreen is DXWrapper's alone.** The test run without our module (23:17, process 27116) had one alt-tab out and back, fine, and quit cleanly; a second start quit from the menu. `DisplayMode=2` now sets the module to logging only (`exclusive: DisplayMode 2: exclusive fullscreen is DXWrapper's own; the module changes nothing`); the 2d code (devices left exclusive, the renderer's request logged, logo without the overlay, display changes passed) is removed. So in mode 2 the videos switch the monitor to 640x480 again, as with DXWrapper alone. Smoke (three runs, the exclusive one checking that nothing is changed) and replay ALL PASSED; installed SHA-1 `46f524a78952`. Crash #3 stays recorded as DXWrapper's. **Next:** phase 3 for borderless and windowed (`[Display] Mode`, installer line, docs); the open item of 2b (black bars for other aspects: `Present` never called).

(Earlier:) **Test set up (2026-12-04, user's choice: exclusive fullscreen stays DXWrapper's, our module only keeps the videos from switching):** `FmvNoModeSwitch=0` in the test folder (our module only logs), launcher 3840x2160; the user plays past the menu and alt-tabs out and back twice. Crash again -> #3 is DXWrapper's own (work around it, report it, or recommend borderless); no crash -> our video handling upsets the restore.

## 7. Tests

- **Offline:** the plain-C parts (the 4:3 rectangle for any screen or window size; emulated vs real mode decisions; `devopt.ini` parsing; window size for each mode) in `tests/display/`, wired into `replay.py`; the stock test learns `[Display] Mode`.
- **In game, each mode:** start with the intros, skip each video with Escape, let one play out, main menu, new game, load a save, alt-tab in the menu and in play, quit. Pass = the monitor never changes mode after start (exclusive: at most once at start), videos at 4:3 in the middle, scaled smoothly; the game at the launcher's resolution, HUD mouse as before, 60 FPS and v-sync unchanged.
- First at 4K with the launcher at native; then the launcher below native; the other monitors and resolutions belong to the deferred resolution pass (ROADMAP "Later").

## 8. Risks and open questions

- **Load order:** confirmed from DXWrapper's source to run at its start-up; phase 0 shows it is before the first `DirectDrawCreate` in practice.
- **GOG's `patch.dll`:** its window hooks and its emulated DirectDraw for the exe's video code sit in the same place as our module. Its `Config.ini` options (`Windowed`, `ScaleMode`) must stay at their defaults or be accounted for. Phase 0 shows the order of hooks.
- **Fighting DXWrapper's own window handling** (`AdjustWindowStyle`, its window procedure filtering): we may need DXWrapper's window settings at specific values; ties the module to DXWrapper's behaviour, so DXWrapper updates need a re-test (as they already do).
- **Where the video frame reaches the screen** decides how much code 5.3 is. If the video code locks the primary surface and writes into it directly, the module must hand it a private surface instead; if it uses `Blt`/`Flip`, the stretch happens there. **Phase 0: it locks the primary directly** (`Lock`/`Unlock` from exe `+18B5C9`/`+18B686`, 25 per second, no `Flip`), so the private-surface case applies.
- **Exclusive mode and alt-tab** (device lost/restored) without a second switch.
- **v-sync in windowed/borderless** through the desktop compositor on a 144 Hz monitor.
- **Players' own `dxwrapper.ini`** (the installer never replaces one): how they get the module's line (`install.bat` adding it, or the fallback loader).
- **The user's DXWrapper combinations of 2026-12-04:** asked before phase 0; the user went straight to phase 0 without listing them, so they stay unrecorded (`DdrawUseNativeResolution`, `DdrawMaintainAspectRatio`, window mode in some combination; "they don't really work"). The test folder's `dxwrapper.ini` has all of them at 0 again (checked 2026-12-04).
- **`BINKW32.DLL` imports `ChangeDisplaySettingsA`** (found 2026-12-04): the video player may switch the monitor itself, outside DirectDraw; phase 0 shows whether it does. If so, the module must also answer Bink's request without switching (DDrawCompat's level, section 2). **Phase 0: it did not** (6.2); the switches come from DXWrapper and Direct3D 9. Still hooked in phase 1 in case another video path uses it.
- **`data\devopt.ini` in the test folder reads as blank lines** (2026-12-04), as after the launcher crash of 2026-12-02: the launcher's resolution may not be readable from it; phase 0 logs it, and the launcher's `GraphicsMode` (also in GOG's `LauncherConfig.ini`) is an index into the renderer's mode table, not a size. **Phase 0: the file is binary** (five 32-bit numbers, no resolution; 6.2), so section 5.2 does not hold: the launcher's resolution is first known at the renderer's `SetDisplayMode`, after the video.
- Seen while reading the logs, unrelated: ~300 "Error occurred in the application" lines (read faults inside `KERNEL32`) in DXWrapper's log at 01:25:57, one second after our DLL loaded; probably harmless memory probes, unconfirmed.

## 9. Later uses of the same module

Once the module exists it can carry other early fixes and features; the ideas are listed in [`EARLY_MODULE_IDEAS.md`](EARLY_MODULE_IDEAS.md) (not planned).

### 6.9 Phase 3a: the setting (2026-12-04)

**User's decisions (2026-12-04):** exclusive fullscreen is DXWrapper's alone; the module's own handling is for borderless and windowed; **borderless is the default**.

**Built:** one player setting replaces the two test switches (`[Debug] FmvNoModeSwitch`, `[Debug] DisplayMode`, both removed):

| `[Display] Mode` | The module | Shown |
|---|---|---|
| `borderless` (default, also when left out) | shows the game (phases 1 and 2b) | a frameless window over the monitor; no resolution switch; videos 4:3 |
| `windowed` | shows the game (2c) | a fixed window with a title bar; sizes remembered |
| `exclusive` | changes nothing, logs only with `DisplayLog=1` | DXWrapper's fullscreen; the monitor switches for the videos and the menu |
| anything else | borderless, logged (`[Display] Mode=... unknown: borderless`) | as borderless |

Values are read case-insensitively. `[Debug] Stock=1` still turns the module off entirely (the game as DXWrapper shows it). `[Debug] DisplayLog` stays (ships 0). The shipped `SoulbringerModern.ini` describes `Mode` under `[Display]`; the test folder's ini got the same text (`Mode=borderless`, `DisplayLog=1`).

**Tests:** smoke runs borderless with `Mode` left out (the default), windowed, `Mode=Exclusive` (nothing changed, the 640x480 request passes) and an unknown value; the test program learns which run it is from a test-only `[Smoke] Run` key. Replay's Stock test classifies `[Display] Mode` (off under Stock where it is read). Smoke and replay ALL PASSED; installed SHA-1 `82e682f08278`.

**With `LoadPlugins = 0` in `dxwrapper.ini`** the module never loads: every `Mode` is DXWrapper's exclusive fullscreen, silently (no crash; the main mod unaffected). A notice from the main mod when the module is missing was offered and declined (user, 2026-12-04).

**Still to do in phase 3:** the installer (the module in `scripts\`, `LoadPlugins = 1` in the shipped and existing `dxwrapper.ini`), the README known issue about the video switch, CHANGELOG; the user's play test in each mode. Open from 2b: black bars for other aspects in borderless (`Present` never called).

### 6.10 Phase 3b: shipped, installer (2026-12-04)

- **Zip:** `make_release.sh` packs `build/sbm_display.asi` as `SoulbringerModern\sbm_display.asi` (next to `D3d7Lib.dll`, so extracting never puts it where it loads by itself).
- **`install.bat`** (`:install_display`, after DXWrapper; skipped with `noddraw`): copies it to `scripts\sbm_display.asi` (our own name, replaced on every install). Then `LoadPlugins`: already 1 -> nothing; 0 in a `dxwrapper.ini` an earlier `install.bat` installed (DXWrapper's marker) -> set to 1 by a one-line PowerShell replace of that key only (`:loadplugins_on`, checked with `findstr` after); 0 in the player's own -> left alone, a NOTE says borderless and windowed need `LoadPlugins = 1`.
- **`uninstall.bat`:** removes `scripts\sbm_display.asi` and the `scripts` folder if that leaves it empty; `dxwrapper.ini` is never removed (`LoadPlugins = 1` stays, harmless without the file).
- **Shipped `dxwrapper.ini`:** `LoadPlugins = 1` with a comment; its fullscreen note now says exclusive is DXWrapper's alone.
- **Docs:** README known issue rewritten (borderless/windowed new; exclusive keeps the switches and #3); `README.txt` (install: the module, `[Display] Mode`; uninstall); CHANGELOG new feature; DXWrapper's README.
- **Tests:** replay's third-party bundle test checks the packing, the install/uninstall lines (including the marker condition) and the shipped `LoadPlugins = 1` and `Mode=borderless`. Installer dry runs in scratch game folders (tests/README, phase 3b checklist): fresh, upgrade over beta.4 (only that one line changed), a player's own `dxwrapper.ini` (unchanged, NOTE), uninstall, reinstall. Smoke and replay ALL PASSED. The installed test-folder module differs from this build only in the PE timestamp.
- **Left as decided:** no notice from the main mod when the module is not loaded (user).

**Next:** the user's play test in each mode with the current test folder; then a release candidate installed by its own `install.bat` into a clean game copy. Open from 2b: black bars for other aspects in borderless.

### 6.11 Monitor choice for the launcher (decided 2026-12-12; built 2026-12-13 as LAUNCHER_PLAN E5; borderless on a secondary monitor checked in game 2026-12-13)

**What a secondary monitor needed besides the adapter (2026-12-13, DEVLOG "E5 first game run" and after):** (1) the exe moves its window to (0,0) at the main monitor's size for the logo: in borderless with a monitor named the window is always kept over that monitor (`below_fix`); (2) the exe reads the pointer, keeps it inside its picture and puts it back, in coordinates that assume its window at (0,0): `GetCursorPos` and `SetCursorPos` from the exe are moved by the window's client origin both ways while the game is in front, and a `ClipCursor` rectangle is replaced by the client area; (3) DXWrapper asks for a display change on the main monitor (`\\.\DISPLAY1` while the game was on DISPLAY2) at the chosen monitor's size, which the 2b rule let through: with a monitor named, borderless and windowed hold every display change. Not covered: below native the exe's pointer positions are moved, not scaled. Windowed and exclusive on a secondary monitor are not yet tried in game.

From LAUNCHER_PLAN step B1 (DEVLOG "Launcher step B1 done"): under DXWrapper the launcher's `Device` reaches only the monitors whose DirectDraw GUIDs differ; with identical graphics cards they collide (on the test PC DISPLAY1 shares DISPLAY3's GUID and is unreachable). **Decided (user, 2026-12-12):** the module picks the monitor, **in all three modes**: a new `[Display] Monitor` (written by the launcher; empty = as today) is read by the module, which creates DXWrapper's Direct3D 9 device on that monitor's adapter (it already hooks `IDirect3D9::CreateDevice`) and, in borderless and windowed, places the window there. In `exclusive` this is the one change the module makes: only the adapter index at `CreateDevice`; everything else stays DXWrapper's (6.8, the 2026-12-04 decision otherwise unchanged). Kept as a small, separate part of the module so a later replacement can take it over or drop it; the launcher depends only on the setting. Not built: design and phases go with the launcher's phase 1 (LAUNCHER_PLAN E2).

## 10. Superseded (first version of this proposal, 2026-12-04)

The first version had **option A** (DXWrapper's window mode with our module only holding the window at full screen) and **option B** (DDrawCompat's method, only if A failed). The user's design replaces both: the module owns the display in every mode, with B's method (section 4) as the core.
