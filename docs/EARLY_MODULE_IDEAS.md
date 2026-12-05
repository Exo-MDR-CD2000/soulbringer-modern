# Ideas for code loaded early by DXWrapper

Idea list written 2026-12-04 (user's request). **Nothing here is planned or built**; every row is an idea, untested, and depends on what the game's code allows. The first piece actually planned is the display module of [`DISPLAY_MODE_PLAN.md`](DISPLAY_MODE_PLAN.md). Move an idea to `ROADMAP.md` only when the user picks it.

## 1. What "loading custom files through DXWrapper" means

- DXWrapper is loaded at process start as the game's `ddraw.dll` (the exe imports GOG's `patch.dll`, which imports `DDRAW.dll`). While starting (in its `DllMain`) it loads extra DLLs listed in `dxwrapper.ini`:
  - `[General] LoadCustomDllPath`: one DLL per line (a list; each line adds one), in order; a failure is only logged.
  - `[Plugins] LoadPlugins = 1`: every `.asi` in DXWrapper's folder (the game root) and in `scripts\` and `plugins\` there (`LoadFromScriptsOnly = 1`: only those two folders); each plugin's `InitializeASI` export is called after loading.
  - Read in DXWrapper's source (`Utils/Utils.cpp` `LoadCustomDll`/`LoadPlugins`, `Dllmain/Dllmain.cpp`), 2026-12-04.
- An `.asi` is an ordinary DLL with another extension. Once loaded it runs inside the game's process and can patch code in memory, hook functions (the game's or Windows'), and read game state, as our renderer proxy `D3d7Lib.dll` already does.
- The Ultimate ASI Loader (ThirteenAG, MIT) does the same loading from a proxy slot of its own (e.g. `dinput.dll`); DXWrapper can itself be loaded that way (`dxwrapper.asi`). Not needed while DXWrapper's `ddraw.dll` slot works; kept as a fallback (DISPLAY_MODE_PLAN 4.1). **DXWrapper stays the wrapper** (user, 2026-12-04).

### What the early module adds over the renderer proxy

| | Renderer proxy (`D3d7Lib.dll`, today) | Early module (`.asi` via DXWrapper) |
|---|---|---|
| Loaded | when the game loads its renderer, ~6 s after start (session 20076), twice (hardware check, then for real) | with DXWrapper at process start, once |
| Sees | the game's renderer calls, the exe and `ai.dll` in memory | everything from second zero: GOG's settings, window creation, the intro videos, every DLL load |
| Renderer | DX7 only (a DX6 proxy would be a second build, DX6_PLAN) | either renderer |
| Direct3D 9 | no (sits above the renderer) | can hook DXWrapper's Direct3D 9 output (overlays, post-processing) |
| Launcher | no | could (DXWrapper loads in `Soulbringer.exe` too) |

Anything not in the right-hand column can be done in the existing DLL.

## 2. Ideas

Columns: **Early?** = needs (or clearly benefits from) the early module; **Effort** = rough size (S small, M medium, L large, XL many weeks).

### Display and window

| Idea | Early? | Effort | Notes |
|---|---|---|---|
| Monitor kept at its resolution through the videos and menus | yes | M | **planned**: DISPLAY_MODE_PLAN (the user's design, 2026-12-04) |
| Windowed / borderless / exclusive modes owned by our module | yes | M | **planned**: DISPLAY_MODE_PLAN 5.5; borderless also makes outside frame generation easier (ROADMAP 0.3 "Frame rate") |
| Intro videos scaled to 4:3, centred, at the launcher's resolution | yes | M | **planned**: DISPLAY_MODE_PLAN 5.3; widescreen videos are impossible (they are 4:3 pictures) |
| Choosing the monitor on multi-monitor PCs | yes | S-M | the game always takes the main one |
| Cursor kept inside the game window | yes | S | in a window or with several monitors |

### Start-up and videos

| Idea | Early? | Effort | Notes |
|---|---|---|---|
| Skip the intro logos, keep the story videos | yes | S-M | GOG's `SkipIntro` is all or nothing |
| Faster start: skip the launcher's hardware check, or a "continue last save" option | yes | M | needs the game's start-up code found |
| Launcher fixes | yes | M | the launcher crashed once (call to address 0, KNOWN_CRASHES #2) |
| GOG's `Config.ini` options set from our ini | yes | S | players no longer edit a file in `%APPDATA%`; read before `patch.dll` uses them? to check (patch.dll reads them in its own `DllMain`, which may run first) |

### Game fixes (in-memory patches)

| Idea | Early? | Effort | Notes |
|---|---|---|---|
| `PathfindingFix` moved into the early module | helps | S | applied before `ai.dll` first runs, and with the DX6 renderer too (today in `src/ai_fix.inc`) |
| Narrow guard against the `ai.dll` crash | no | M | at the bad read (`ai.dll` + `0x32B54`, KNOWN_CRASHES #1) instead of GOG's catch-all `SkipAiFix2`; paused while DXWrapper runs clean |
| Retail build's fixes applied in memory | no | M-L | e.g. the newer script file UCyborg mentions; no game files shipped; needs the retail data examined (user's OK for downloads) |
| Missing save-slot folders created | helps | S | the game can't create one and silently fails to save (CLAUDE.md "Saves") |
| Large address space (4 GB instead of 2 GB) | n/a | - | can't be set from inside a running game: needs the exe's header flag (`LARGE_ADDRESS_AWARE.md`, not planned) |

### Timing and frame rate

| Idea | Early? | Effort | Notes |
|---|---|---|---|
| Our own evenly paced 60 FPS limiter | no | S-M | only if DXWrapper's `LimitPerFrameFPS` ever stutters |
| Uncapped frame rate | no | XL | deferred, too big for now (user, 2026-12-04; ROADMAP 0.3 "Frame rate") |
| Game speed control (faster walking in visited areas, slow motion) | no | L | needs the game's timing found first |

### Input

| Idea | Early? | Effort | Notes |
|---|---|---|---|
| Key remapping, including keys the game won't let you change | helps | M | DirectInput hooks, as `dinput_mouse.inc` does for the mouse |
| Mouse: raw input, sensitivity, the camera-mouse option done our way | helps | M | GOG's `MouseCamera`/`ReverseMouse` exist in `patch.dll`; the game reads the mouse with `GetDeviceState` |
| Controller support (gamepad to mouse and keys) | helps | L | |
| Quick save / quick load keys | no | M-L | only if the game's save code can be called directly |

### Graphics on Direct3D 9 (DXWrapper's output)

| Idea | Early? | Effort | Notes |
|---|---|---|---|
| Forced anisotropic filtering on world textures | yes | S-M | visible upgrade at 4K; check DXWrapper's own options first (`AnisotropicFiltering`) |
| Post-processing: sharpening, colour/gamma, anti-aliasing (e.g. SMAA), maybe ambient occlusion | yes | M-L | on the final Direct3D 9 frame; the HUD and text must be left out or handled |
| Full-resolution screenshots (PNG, HUD on or off) | yes | S-M | today F11 saves a BMP from the renderer side |
| A Direct3D 9 overlay: settings menu, FPS and frame-time display, messages | yes | L | the base for the in-game settings menu (ROADMAP 0.4) and later items |

### Sound

| Idea | Early? | Effort | Notes |
|---|---|---|---|
| Separate music / voice / effects volumes | no | M | only if the game mixes them itself |
| Replacement audio (higher-quality music or speech) | no | M | only if a community makes it; never shipped by us |

### Tools for development

| Idea | Early? | Effort | Notes |
|---|---|---|---|
| Logging from the first second: mode and window changes, DLL loads | yes | S | DISPLAY_MODE_PLAN phase 0 |
| Crash recorder from the start (registers, recent calls) | yes | S | like `tools/renderlog`'s vectored handler, also before the renderer loads |
| Debug camera, teleport, free camera for screenshots | no | L | needs the game's camera and position data found |

### Other

| Idea | Early? | Effort | Notes |
|---|---|---|---|
| Statistics (playtime, kills) or achievements | no | M | possible if wanted |

## 3. Rough order by value and effort (a suggestion, not agreed)

1. The display module: modes, FMVs, no mode switches (DISPLAY_MODE_PLAN, planned).
2. Game fixes moved into the early module (`PathfindingFix`, save-slot folders).
3. Per-video intro skipping; GOG's options from our ini.
4. Anisotropic filtering and sharpening.
5. A Direct3D 9 overlay for the settings menu.
6. Input remapping and controller support.
7. Frame rate: deferred.

## 4. Limits that apply to all of them

- Addresses are for the GOG/Steam exe (`SoulbringeVCnoeax.exe`); the retail exe needs its own.
- Verify bytes before every patch; undo everything on unload (CLAUDE.md "Safety rules").
- Two mods patching the same place conflict; GOG's `patch.dll` already hooks window creation, DirectInput, `GetTickCount` and the AI update.
- Code inside the game can crash it: every idea needs its own switch, `Stock` classification and logging (CLAUDE.md "Settings").
- The early module starts while Windows holds the loader lock: install hooks only, do nothing heavy there.
