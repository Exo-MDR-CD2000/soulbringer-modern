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

`install.bat` copies `dxwrapper.ini` only where the game folder has none, and `uninstall.bat` never removes it (as with the player's other settings files). Run the game **without** a Windows compatibility mode on the exe: its DirectDraw shims and DXWrapper are not meant to be combined.

## Updating

1. Download a new release from <https://github.com/elishacloud/dxwrapper/releases> (32-bit `dxwrapper.dll` and the `ddraw.dll` stub).
2. Replace `ddraw.dll`, `dxwrapper.dll` and `License.txt`; keep `dxwrapper.ini` unless the settings template changed (then carry the five settings above over).
3. Update the version and SHA-256 above (the replay test checks them against the files).
4. Test in game: start, FMVs, main menu, gameplay to the Guard Captain area, alt-tab, no flicker.
