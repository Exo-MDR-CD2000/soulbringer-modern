# DXWrapper (third-party, unmodified)

[DXWrapper](https://github.com/elishacloud/dxwrapper) by Elisha Riedlinger: a wrapper that draws the game's DirectDraw / Direct3D 7 through Direct3D 9 (`Dd7to9`) and keeps Soulbringer running on modern Windows. It is **not** part of Soulbringer Modern's code. It replaced DDrawCompat as the bundled wrapper on 2026-12-02 (user's decision: under DDrawCompat the game crashed in `ai.dll` early in play; with DXWrapper not once in the same places; docs/KNOWN_CRASHES.md #1). The release zip carries it in `SoulbringerModern\dxwrapper\`; `install.bat` copies it into the game folder if there is no `ddraw.dll` there (see the README, "Install").

| File | What | Licence |
|---|---|---|
| `ddraw.dll` | DXWrapper's stub ("DxWrapper Stub" 1.9.8700.25), 32-bit, unmodified: loads `dxwrapper.dll` from the same folder | zlib-style: `License.txt` |
| `dxwrapper.dll` | DXWrapper 1.9.8700.25, 32-bit, unmodified | `License.txt` |
| `dxwrapper.ini` | the settings for Soulbringer: DXWrapper's `AllSettings.ini` (every key; from the release's full download, same `dxwrapper.dll`) with the user's tested values and a header comment (2026-12-03) | |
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
| `[Compatibility] SingleProcAffinity` | 1 | the game on one CPU core. **Required**: without it the screen flickers and the game slows down. DDrawCompat did the same on its own |
| `[Compatibility] ConfigureDpiAwareness` | 5 | per-monitor DPI aware (v2). Ignored when the exe has Windows' high-DPI override |
| `[d3d9] EnableVSync` | 1 | v-sync |
| `[d3d9] LimitPerFrameFPS` | 60 | the game runs too fast above 60 FPS |
| `[d3d9] EnableCursorClip` | 1 | keeps the mouse inside the game window. Without it, with several monitors, the hidden Windows cursor moves onto the other monitors while the game's own cursor stops at the edge, and things there light up under it (user, 2026-12-04; on by default since then) |
| `[Plugins] LoadPlugins` | 1 | loads Soulbringer Modern's display module, `scripts\sbm_display.asi` (borderless or windowed without resolution switches, `SoulbringerModern.ini` `[Display] Mode`; 2026-12-04). `install.bat` also sets it in a `dxwrapper.ini` an earlier `install.bat` put there (its marker), and only says so for a player's own |

Left off on purpose: `FullscreenWindowMode` (borderless, but DXWrapper still sets the display mode to the game's size, so it did not help; user, 2026-12-03), `EnableDsoundWrapper` (DSOAL supplies `dsound.dll`), `HandleExceptions` (would hide crashes), `DDrawCompat` (DXWrapper's built-in DDrawCompat v0.3.2), `Dinputto8` (no gain for this game's mouse, see below).

**Known issue (DXWrapper alone, i.e. `[Display] Mode=exclusive` or `LoadPlugins = 0`; borderless and windowed avoid it through the display module):** the intro videos (Bink) open DirectDraw at 640x480 and the game at its own resolution, so the screen changes mode at the videos and again at the main menu; skipping a video can flick the game out of fullscreen for a moment. Not avoided by `FullscreenWindowMode` (2026-12-03) nor by the closest other settings the user tried on 2026-12-04 (`DdrawUseNativeResolution`, `DdrawMaintainAspectRatio`, window mode). DDrawCompat did not change the mode (it fakes the mode change; see `docs/DISPLAY_MODE_PLAN.md`). Planned fix, nothing built (`docs/DISPLAY_MODE_PLAN.md`, user's design 2026-12-04): a module of ours, loaded early by DXWrapper itself (`LoadPlugins`/`LoadCustomDllPath`, both 0/empty in the bundled ini today), that owns the display modes (windowed / borderless / exclusive), only ever asks DXWrapper for the launcher's resolution and scales the 4:3 videos itself. DXWrapper stays the wrapper and keeps the frame cap, v-sync and DPI awareness; its own display settings (`EnableWindowMode`, `FullscreenWindowMode`, `Ddraw*Resolution`) are not relied on and may be set to fixed values by then.

`install.bat` copies `dxwrapper.ini` only where the game folder has none, and `uninstall.bat` never removes it (as with the player's other settings files). Run the game **without** a Windows compatibility mode on the exe: its DirectDraw shims and DXWrapper are not meant to be combined. The high-DPI override ("Override high DPI scaling behavior", logged as `HighDpiAware`) is not a compatibility mode and is fine.

## Other settings (research, 2026-12-03)

Checked against DXWrapper's source (`Settings.h`, `Settings.cpp`, `ddraw/IDirectDrawX.cpp`, `d3d9/IDirect3D9Ex.cpp`), its wiki, `dxwrapper.dll`'s strings and DXWrapper's logs of 2026-12-03 (DEVLOG 2026-12-03, "DXWrapper settings revisited").

- **Logging:** `[General] DisableLogging = 0` as DXWrapper ships it, so it writes `dxwrapper-<exe>.log` in the game folder. Kept on (user, 2026-12-03): only Soulbringer Modern's own logs must ship off. The log is useful for reports (device, display mode, DPI, errors).
- **Mouse:**

  | Setting | Section | What it does | Effect today |
  |---|---|---|---|
  | `EnableCursorClip` | `[d3d9]` | keeps the cursor inside the game window (multiple monitors) | works; shipped 1 since 2026-12-04 |
  | `HideWindowFocusChanges` | `[d3d9]` | hides "lost focus" / "minimized" messages from the game | shipped 0 |
  | `DdrawFilterActivateApp` | `[Dd7to9]` | blocks `WM_ACTIVATEAPP` from the game | shipped 0 |
  | `FixHighFrequencyMouse` | `[dinput8]` | combines several buffered mouse reports into one (mice at 1000 Hz or more) | none for this game |
  | `MouseMovementFactor`, `...X`, `...Y` | `[dinput8]` | mouse speed, overall or per axis (0 = off; turns on `FixHighFrequencyMouse`) | not tried |
  | `MouseMovementPadding`, `...X`, `...Y` | `[dinput8]` | extra movement to pass a game's dead zone (turns on `FixHighFrequencyMouse`) | not tried |
  | `FilterNonActiveInput`, `DeviceLookupCacheTime` | `[dinput8]` | no input while unfocused; cache the device list | shipped 0 |

  The `[dinput8]` settings need `[Compatibility] Dinputto8 = 1` (the game uses DirectInput 7). Tried 2026-12-03: DXWrapper redirected the game's DirectInput to 8 and Soulbringer Modern's HUD mouse patch kept working on DXWrapper's device, but `FixHighFrequencyMouse` made no felt difference: the game reads the mouse only with `GetDeviceState` (movement totals), not the buffered reports the fix combines. `Dinputto8` stays 0. `DdrawEnableMouseHook` (wiki) is not in this build.
- **DPI:** `[Compatibility] ConfigureDpiAwareness`: 1 system-aware, 2 unaware, 3 unaware GDI-scaled, 4 per-monitor, 5 per-monitor v2; 0 or missing = 1 (the old key `DisableHighDPIScaling` is used only when it is unset). Shipped 5. DXWrapper applies it at start (`SetProcessDpiAwarenessContext` or older); its log shows `Set DPI awareness to '...'`, or `DPI awareness was already configured by the process.` when the exe has Windows' high-DPI override (`__COMPAT_LAYER = "HighDpiAware"`), which then wins. Not yet tested without the override (DXWrapper sets it when `ddraw.dll` loads, possibly after the game's window exists). Soulbringer Modern's log shows the override (`system: ... compatibility mode:`).
- **Texture glitches:** what DXWrapper handles (the Direct3D 7 to 9 conversion: colour keys, palettes, surface locks, gamma, lost surfaces; anisotropic filtering, anti-aliasing) and what Soulbringer Modern can fix itself: `docs/TEXTURE_LOADER_PLAN.md` section 9.15.
- **Memory:** `D3d9to9Ex` measured worse (~320 MB less free) and stays 0; the other memory-related settings: `docs/TEXTURE_LOADER_PLAN.md` section 9.11.

## Updating

1. Download a new release from <https://github.com/elishacloud/dxwrapper/releases> (32-bit `dxwrapper.dll` and the `ddraw.dll` stub).
2. Replace `ddraw.dll`, `dxwrapper.dll` and `License.txt`; rebuild `dxwrapper.ini` from the new release's `AllSettings.ini` if it changed (carry the header and the settings above over).
3. Update the version and SHA-256 above (the replay test checks them against the files).
4. Test in game: start, FMVs, main menu, gameplay to the Guard Captain area, alt-tab, no flicker.
