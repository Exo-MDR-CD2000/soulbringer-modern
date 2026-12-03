<p align="center"><img src="docs/banner.png" alt="Soulbringer Modern" width="100%"></p>

# Soulbringer Modern

Makes **Soulbringer** (Gremlin Interactive / Infogrames, 2000) play properly on modern Windows PCs and widescreen monitors. It's a mod, not a source port: a small drop-in DLL for your own copy of the game. The game's files are not modified.

> **Status:** 0.2.0 in development. Latest test build: **0.2.0-beta.2** on the [Releases](https://github.com/Exo-MDR-CD2000/soulbringer-modern/releases) page. Developed and play-tested at 4K (3840 × 2160, 16:9). What's new: [CHANGELOG.md](CHANGELOG.md). **This branch (`texture-work`, test build 0.2.0-beta.3) adds HD textures, in testing.**

## Features

- **Widescreen**: the 3D world at the correct proportions on any aspect ratio (16:9, 16:10, 21:9…); you see more at the sides instead of a stretched picture.
- **Menus** at their original 4:3 shape with black bars, instead of stretched.
- **HUD** with correct proportions, in four layouts (`split`, `right`, `center`, `stretched`), with clicks and tooltips where the buttons are drawn.
- **Readable text**: all text enlarged by the game itself (lines wrap, boxes grow), with sizes by category and screen.
- **Sharp fonts**: every game font redrawn at high resolution in the game's own colours and style.
- **Conversations**: square character portraits, larger dialogue text.
- **EAX environmental audio** (reverb that changes with the place), through the bundled [DSOAL](https://github.com/kcat/dsoal).
- **Larger mouse cursor**, an optional **aspect-ratio cap** for ultrawide screens.
- **HD textures** *(in testing)*: replacement textures four times the game's size from an HD texture pack you add (see [HD textures](#hd-textures)), for menus and HUD and for the world separately, with optional compression that keeps memory low.
- Bundled **[DXWrapper](https://github.com/elishacloud/dxwrapper)**, set up for Soulbringer, which most PCs need to run the game at all.

The pre-rendered videos (FMV) keep their original 4:3 picture with black bars; cutscenes played in the game engine are widescreen like the rest of the game.

## Requirements

- Soulbringer from **GOG** or **Steam** (both ship the same build, with GOG's 2012 compatibility patch).
- A Windows PC (tested on Windows 10).
- For EAX: the **Microsoft Visual C++ 2015-2022 Redistributable, x86 (32-bit)**, also on 64-bit Windows: most gaming PCs have it. If it is missing, `install.bat` says so and installs everything except DSOAL; get it from [Microsoft](https://aka.ms/vs/17/release/vc_redist.x86.exe) and run `install.bat` again. It is not included with this mod.

## Install

1. Download `SoulbringerModern-<version>.zip` from [Releases](https://github.com/Exo-MDR-CD2000/soulbringer-modern/releases).
2. **Updating?** Back up your `SoulbringerModern.ini` first: the zip contains the default one, and extracting can overwrite yours.
3. Extract the zip into your Soulbringer folder, the one that contains `SoulbringeVC.exe`. Usually:
   - GOG: `C:\GOG Games\Soulbringer` or `C:\Program Files (x86)\GOG Galaxy\Games\Soulbringer`
   - Steam: `C:\Program Files (x86)\Steam\steamapps\common\Soulbringer`
4. Double-click **`install.bat`** in that folder.
5. In the game's launcher: choose your monitor's **native resolution**, and leave **EAX off** (EAX works through DSOAL with that setting; the launcher's EAX option starts a version of the game that can't run on modern Windows).
6. Play. With EAX working, the top of the screen says **"EAX 2.0 on (DSOAL)"** for 10 seconds after the start.

What `install.bat` does:
- puts Soulbringer Modern's renderer in place (the game's own is kept as `D3d7Lib_orig.dll`), in the game folder and in `data\Stealth\Render`;
- adds **DXWrapper** (`ddraw.dll`, `dxwrapper.dll` and its settings file `dxwrapper.ini`) and **DSOAL** (`dsound.dll`, `dsoal-aldrv.dll`) to the game folder, **only where there are none yet**. Files you already have are never replaced or removed; the one exception is a DDrawCompat `ddraw.dll` that an earlier Soulbringer Modern installed, which is replaced by DXWrapper.
- installs DSOAL only if the 32-bit Visual C++ runtime it needs is on the PC (without it the game would not start); otherwise it shows an error with the download link.

Options: `install.bat noddraw` leaves DXWrapper out, `install.bat noeax` leaves DSOAL out (both can be combined). Run them from a command prompt or PowerShell in the game folder (in PowerShell: `.\install.bat noeax`).

**Updating from an earlier version:** extract the new zip over the old one and run `install.bat` again. Settings files from 0.2.0 development builds before 2026-11-28 are not read any more; start from the new `SoulbringerModern.ini`.

## Uninstall

Double-click **`uninstall.bat`** in the game folder. It restores the game's renderer and removes DXWrapper and DSOAL if `install.bat` put them there. You can then delete `SoulbringerModern.ini`, the `SoulbringerModern` folder and the two `.bat` files.

Most PCs need a DirectDraw wrapper to run the game; if it no longer starts after uninstalling, put a wrapper's `ddraw.dll` back.

## Settings

Everything is in **`SoulbringerModern.ini`** in the game folder, explained line by line in the file. The main ones:

| Setting | Default | What it does |
|---|---|---|
| `[Display] Widescreen` | `1` | `0` = the original stretched picture |
| `[Display] MaxAspect` | `0` | cap such as `16:9` or `21:9`; wider screens get black side bars |
| `[Interface] Layout` | `1` | `0` = original stretched menus and HUD |
| `[Interface] Hud` | `split` | `split`, `right`, `center` or `stretched` |
| `[Interface] CursorSize` | `200` | cursor size in percent |
| `[Text] Size` | `200` | size of all text in percent (50-600); finer sizes in `[Text.Menus]`, `[Text.Screens]`, `[Text.Game]` |
| `[Fonts] All` | `Sharp` | `Original` = the game's own letters; per font in the same section |
| `[Textures] Interface` | `1` | HD textures for menus, HUD and item pictures (needs an HD pack, see below) |
| `[Textures] World` | `1` | HD textures for everything else |
| `[Textures] Compress` | `0` | experimental: `1` keeps HD textures compressed (about an eighth of the memory, faster loading, almost no visible difference) |

`[Debug]` holds settings for troubleshooting and development; leave them as they are for normal play.

### HD textures

Soulbringer Modern can show replacement textures four times the game's size. They are **not included**: it reads the format of the **[HD Textures](https://www.nexusmods.com/soulbringer/mods/2) pack by HelloKittyDeathMachine on Nexus Mods** (its `hd\` and `hd_b16\` folders).

1. Download the pack from [its Nexus Mods page](https://www.nexusmods.com/soulbringer/mods/2).
2. **Copy the pack's `hd` and `hd_b16` folders, as they are, into the `HDTextures` folder** in your game folder (it comes with Soulbringer Modern), so you have `HDTextures\hd\` and `HDTextures\hd_b16\`. The pack's own `d3d7lib.dll` and `d3d7lib_orig.dll` are not needed: **don't** copy them into the game folder (they would replace Soulbringer Modern's renderer; if that happened, run `install.bat` again).
3. That's it: with `[Textures] Interface=1` and `World=1` (the defaults) the menus, the HUD and the world use the HD textures; textures the pack doesn't have look as before.
4. Optional, experimental: `[Textures] Compress=1` keeps the HD textures compressed. In tests it cut their memory to about an eighth and made loading faster, with almost no visible difference. The game is a 32-bit program with 2 GB of memory, so this leaves it far more room.

To remove them, delete `hd` and `hd_b16` from the `HDTextures` folder (or set `Interface=0` and `World=0`); `uninstall.bat` leaves the folder alone. `[Debug] TexturePackDir` can point at another folder holding `hd` and `hd_b16`.

The text, fonts and everything else work the same with or without HD textures. Soulbringer Modern also checks free memory at start-up and enlarges fewer textures if memory is short.

### Frame rate

The game runs too fast above 60 FPS. The bundled `dxwrapper.ini` (in the game folder) already limits it, and sets what else Soulbringer needs:

```ini
[Compatibility]
Dd7to9                     = 1    ; DirectDraw / Direct3D 7 through Direct3D 9
SingleProcAffinity         = 1    ; one CPU core: required, without it the screen flickers
[d3d9]
EnableVSync                = 1
FullscreenWindowMode       = 1    ; borderless fullscreen, no display mode switch
LimitPerFrameFPS           = 60
```

Do not set a Windows compatibility mode (e.g. Windows 7) on the game exe together with DXWrapper. All of DXWrapper's settings: [its wiki](https://github.com/elishacloud/dxwrapper/wiki/Configuration).

## Troubleshooting

If something looks wrong, try these in `SoulbringerModern.ini`, one at a time:

1. `[Debug] HideSpaceQuads=0` (thin lines in text)
2. `[Debug] HudMouse=0` (HUD clicks)
3. `[Fonts] All=Original` (fonts)
4. `[Debug] TextHook=0` (text layout)
5. `[Interface] Hud=stretched`, then `[Interface] Layout=0` (screen layout)
6. `[Textures] Compress=0`, then `[Textures] Interface=0` and `World=0` (HD textures)

`[Debug] Stock=1` turns every enhancement off at once (including HD textures and the EAX message), whatever the other settings say.

**Checking EAX**: besides the on-screen message, `[Debug] Log=1` writes `eax:` lines to `SoulbringerModern_<exe>_<number>.log` in the game folder. To see every reverb setting the game sends, start the launcher from PowerShell in the game folder with DSOAL's log at level **4** (keep it short: the file grows by tens of MB per minute):

```powershell
$env:DSOAL_LOGLEVEL = '4'; $env:DSOAL_LOGFILE = "$PWD\dsoal.log"; .\Soulbringer.exe
```

## Known issues

- Only 4K (3840 × 2160, 16:9) has been play-tested. Other resolutions are checked offline; ultrawide screens are untested (`MaxAspect` can cap them).
- Fixed panels such as the options menu can cut off text that is set very large. Some text follows its category's size until it gets a setting of its own.
- The interface font's letter spacing can look uneven at large sizes.
- World clicks in the narrow strips beside the HUD act slightly above the bar or left of the column.
- HD textures are in testing: only the start of the game has been played with them; which textures count as menus/HUD (`[Textures] Interface`) was worked out from the game's files and the first areas.
- **The game can crash at the Guard Captain's conversation, and in the area you go to after getting his quest, a few seconds after arriving and moving** (Windows names `ai.dll`): a bug in the game's own pathfinding code (it also happens with HD textures off, and was seen before they existed); GOG's compatibility patch only partly fixes it. It happens again in a new playthrough. All these crashes were with DDrawCompat, the wrapper bundled up to 0.2.0-beta.3; with the DXWrapper bundled now it did not happen in a play test. Save before talking to him, and keep your save folders (`data\save\save0` … `save6`, `save-1`, `save-2`): without them the game cannot save. Details and every crash found so far: [docs/KNOWN_CRASHES.md](docs/KNOWN_CRASHES.md).

## For developers

- Build: **LLVM** (clang, lld-link, llvm-dlltool) and **Python 3**; no Visual Studio or Windows SDK. `./build.sh` (or `build.cmd`) gives `build/D3d7Lib.dll`; `./make_release.sh` packs the zip.
- Tests: `python3 tests/replay/replay.py` (needs a C compiler; set `CC=clang` on Windows). See [tests/README.md](tests/README.md).
- Every push is built and tested by GitHub Actions; a version tag `v<version>` creates a draft release.
- The banner is original artwork: `docs/branding/banner.svg`, rendered by `tools/render_branding.py` ([docs/branding/README.md](docs/branding/README.md)).
- How it works and everything found so far: [CLAUDE.md](CLAUDE.md) (overview and rules), [docs/DEVLOG.md](docs/DEVLOG.md) (findings, addresses), [docs/RENDERER_API.md](docs/RENDERER_API.md), [docs/ROADMAP.md](docs/ROADMAP.md); HD textures: [docs/TEXTURE_LOADER_PLAN.md](docs/TEXTURE_LOADER_PLAN.md), [docs/OWN_TEXTURE_PACK_PLAN.md](docs/OWN_TEXTURE_PACK_PLAN.md); crashes found while play-testing: [docs/KNOWN_CRASHES.md](docs/KNOWN_CRASHES.md).

Supported game files (checked by the mod before it patches anything):

| File | SHA-256 |
|---|---|
| `SoulbringeVCnoeax.exe` | `4816ee96b7077b5f4ad2f1bb43cc60a95d073bbf02aef7be09f241ae0cc5c304` |
| `SoulbringeVC.exe` | `57c2d217d51ae21d4f267a96b6d0d872a21081024a5fe8332383d4dd264c75e9` |
| `D3d7Lib.dll` (original renderer) | `a76cdfb79a4a238d117ab599f8b6834e187b19617986192ee660de2b4a87152b` |

## Legal

This project contains **no game code, art or data** and only works with a legally owned copy of Soulbringer. Soulbringer is © its respective rights holders. This project is not affiliated with or endorsed by them, GOG or Valve.

## Credits

- Reverse-engineered and written by Claude (Anthropic), directed and play-tested by the repository owner.
- Inspired by [requiem-modern](https://github.com/xkaliva0/requiem-modern).
- [DXWrapper](https://github.com/elishacloud/dxwrapper) by Elisha Riedlinger (zlib-style licence, licence notice in the zip), bundled unmodified.
- [DDrawCompat](https://github.com/narzoul/DDrawCompat) by narzoul, bundled up to 0.2.0-beta.3.
- [DSOAL](https://github.com/kcat/dsoal) and [OpenAL Soft](https://github.com/kcat/openal-soft) by Chris Robinson (kcat) and contributors (GNU LGPL), bundled unmodified; licences and source with each release.
- Banner: original artwork drawn for this project (no game art), lettered in Soulbringer Uncial and Soulbringer Text.
- Fonts (SIL Open Font License): [Cardo](https://scholarsfonts.net/cardofnt.html) by David J. Perry; [Montserrat](https://github.com/JulietaUla/Montserrat) by the Montserrat Project Authors; [Eagle Lake](https://fonts.google.com/specimen/Eagle+Lake) by Astigmatic (Brian J. Bonislawsky), bundled as "Soulbringer Uncial" with lining figures; [MedievalSharp](https://fonts.google.com/specimen/MedievalSharp) by wmk69; **Soulbringer Text** and **Soulbringer Credits**, upscaled versions of the game's own fonts made for this project.
- GOG for the 2012 compatibility patch shipped with the game.
- HelloKittyDeathMachine, author of the [HD Textures](https://www.nexusmods.com/soulbringer/mods/2) pack on Nexus Mods, whose pack format (and proof that the game's renderer takes textures four times larger) the HD textures build on. The pack is theirs and is not included here.
