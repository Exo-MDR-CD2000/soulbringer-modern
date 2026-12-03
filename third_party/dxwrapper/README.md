# DXWrapper (third-party, unmodified)

[DXWrapper](https://github.com/elishacloud/dxwrapper) by Elisha Riedlinger: a wrapper that draws the game's DirectDraw / Direct3D 7 through Direct3D 9 (`Dd7to9`) and keeps Soulbringer running on modern Windows. It is **not** part of Soulbringer Modern's code. It replaced DDrawCompat as the bundled wrapper on 2026-12-02 (user's decision: under DDrawCompat the game crashed in `ai.dll` early in play; with DXWrapper not once in the same places; docs/KNOWN_CRASHES.md #1). The release zip carries it in `SoulbringerModern\dxwrapper\`; `install.bat` copies it into the game folder if there is no `ddraw.dll` there (see the README, "Install").

| File | What | Licence |
|---|---|---|
| `ddraw.dll` | DXWrapper's stub ("DxWrapper Stub" 1.9.8700.25), 32-bit, unmodified: loads `dxwrapper.dll` from the same folder | zlib-style: `License.txt` |
| `dxwrapper.dll` | DXWrapper 1.9.8700.25, 32-bit, unmodified | `License.txt` |
| `dxwrapper.ini` | the settings for Soulbringer (the user's tested file, a header comment added; everything else as DXWrapper's full settings template) | |
| `License.txt` | DXWrapper's licence notice: its own licence and the third-party parts (d3d8to9, Detours, DirectXMath and others) | |

The licence allows redistribution; it asks that the origin is not misrepresented and that the notice stays with the files: `License.txt` travels with the DLLs, and the README credits DXWrapper.

## Version

- DXWrapper 1.9.8700.25 (version resource of both DLLs), from <https://github.com/elishacloud/dxwrapper/releases>.
- `ddraw.dll`: 485,888 bytes, SHA-256 `b8b878e29c2931d6a8d064665c4c93edb28a0105152e7247f8f543c1603985c3`.
- `dxwrapper.dll`: 8,023,552 bytes, SHA-256 `23a2889e0785a02f17f1ee764254bf22b937fc5bdc6ed6374201a9f50cc7b43d`.
- Taken from the user's Steam game folder, where the play test of 2026-12-02 ran; not compared byte for byte with the release download.

## Settings

Only these differ from DXWrapper's defaults (the header of `dxwrapper.ini` repeats them):

| Setting | Value | Why |
|---|---|---|
| `[Compatibility] Dd7to9` | 1 | draw DirectDraw / Direct3D 7 through Direct3D 9 |
| `[Compatibility] SingleProcAffinity` | 1 | the game on one CPU core. **Required**: without it the screen flickers. DDrawCompat did the same on its own |
| `[d3d9] EnableVSync` | 1 | v-sync |
| `[d3d9] FullscreenWindowMode` | 1 | borderless fullscreen: no display mode switch |
| `[d3d9] LimitPerFrameFPS` | 60 | the game runs too fast above 60 FPS |

Left off on purpose: `EnableDsoundWrapper` (DSOAL supplies `dsound.dll`), `HandleExceptions` (would hide crashes), `Dinputto8` (Soulbringer Modern patches the game's DirectInput mouse for the HUD; untested together).

`install.bat` copies `dxwrapper.ini` only where the game folder has none, and `uninstall.bat` never removes it (as with the player's other settings files). Run the game **without** a Windows compatibility mode on the exe: its DirectDraw shims and DXWrapper are not meant to be combined. The high-DPI override ("Override high DPI scaling behavior", logged as `HighDpiAware`) is not a compatibility mode and is fine.

## Other settings (research, 2026-12-03)

Checked against the bundled template, `dxwrapper.dll`'s strings and DXWrapper's own log (session of 2026-12-03 01:42). Nothing here changes the shipped `dxwrapper.ini`.

- **Logging:** `[General] DisableLogging = 0` as DXWrapper ships it, so it writes `dxwrapper-<exe>.log` in the game folder. Kept on (user, 2026-12-03): only Soulbringer Modern's own logs must ship off. The log is useful for reports (device, display mode, DPI, errors).
- **Mouse:**

  | Setting | Section | What it does | Effect today |
  |---|---|---|---|
  | `EnableCursorClip` | `[d3d9]` | keeps the cursor inside the game window (multiple monitors, borderless) | works when set to 1 (shipped 0) |
  | `FixHighFrequencyMouse` | `[dinput8]` | for mice polling at 1000 Hz or more (jumpy or too-fast movement in old games) | none |
  | `MouseMovementFactor`, `...X`, `...Y` | `[dinput8]` | mouse speed, overall or per axis | none |
  | `MouseMovementPadding`, `...X`, `...Y` | `[dinput8]` | handling of very small movements (exact behaviour: DXWrapper wiki) | none |

  The `[dinput8]` settings act only when DXWrapper also wraps the game's DirectInput (`[Compatibility] Dinputto8 = 1`), which stays 0: Soulbringer Modern patches the game's DirectInput mouse for the HUD (`src/dinput_mouse.inc`) and the two are untested together. To try them: set `Dinputto8 = 1` and check HUD clicks, tooltips and the cursor in menus and gameplay.
- **DPI:** no DPI setting in the template, unlike DDrawCompat (narzoul's), which lets you choose the kind of DPI awareness (e.g. per monitor). DXWrapper makes the game DPI-aware **by itself** at start (`ConfigureDpiAwareness`: `SetProcessDpiAwarenessContext`, `SetProcessDpiAwareness` or `SetProcessDPIAware`, whichever Windows has). Its log shows `Configuring DPI awareness...` and, when the exe already has Windows' high-DPI override (`__COMPAT_LAYER = "HighDpiAware"`), `DPI awareness was already configured by the process.` The DLL also knows a key `DisableHighDPIScaling` that is not in the template; it appears to be on by default (DXWrapper configured DPI without it); its values are not confirmed. Either DXWrapper or the exe's override is enough; Soulbringer Modern's log shows which one is set (`system: ... compatibility mode:`).
- **Texture glitches:** what DXWrapper handles (the Direct3D 7 to 9 conversion: colour keys, palettes, surface locks, gamma, lost surfaces; anisotropic filtering, anti-aliasing) and what Soulbringer Modern can fix itself: `docs/TEXTURE_LOADER_PLAN.md` section 9.15.
- **Memory:** `D3d9to9Ex` measured worse (~320 MB less free) and stays 0; the other memory-related settings: `docs/TEXTURE_LOADER_PLAN.md` section 9.11.

## Updating

1. Download a new release from <https://github.com/elishacloud/dxwrapper/releases> (32-bit `dxwrapper.dll` and the `ddraw.dll` stub).
2. Replace `ddraw.dll`, `dxwrapper.dll` and `License.txt`; keep `dxwrapper.ini` unless the settings template changed (then carry the five settings above over).
3. Update the version and SHA-256 above (the replay test checks them against the files).
4. Test in game: start, FMVs, main menu, gameplay to the Guard Captain area, alt-tab, no flicker.
