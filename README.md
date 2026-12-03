<p align="center"><img src="docs/banner.png" alt="Soulbringer Modern" width="100%"></p>

# Soulbringer Modern

A mod that makes **Soulbringer** (Gremlin Interactive / Infogrames, 2000) run well on modern Windows PCs and widescreen monitors. It's a small drop-in DLL for your own copy of the game; the game's files are not modified.

**Latest test build:** 0.2.0-beta.4 on the [Releases](https://github.com/Exo-MDR-CD2000/soulbringer-modern/releases) page · [What's new](CHANGELOG.md) · Tested at 4K (3840 × 2160, 16:9)

## Features

- **Widescreen** at the correct proportions (16:9, 16:10, 21:9…)
- **Menus at their original 4:3 shape**, and a **HUD** that isn't stretched (four layouts)
- **Larger, sharper text**: every font redrawn at high resolution
- **EAX audio** (reverb that changes with the place) through the bundled [DSOAL](https://github.com/kcat/dsoal)
- **HD textures** *(in testing)* from a texture pack you add
- Larger mouse cursor, square conversation portraits
- Bundled **[DXWrapper](https://github.com/elishacloud/dxwrapper)**, set up for Soulbringer, which most PCs need to run the game

The pre-rendered videos stay 4:3; in-game cutscenes are widescreen.

## Requirements

- Soulbringer from **GOG** or **Steam** (both are the same build)
- Windows (tested on Windows 10)
- For EAX: the [Microsoft Visual C++ Redistributable, x86](https://aka.ms/vs/17/release/vc_redist.x86.exe) (most gaming PCs already have it; `install.bat` tells you if it's missing)

## Install

1. Download the zip from [Releases](https://github.com/Exo-MDR-CD2000/soulbringer-modern/releases).
2. Extract it into your Soulbringer folder (the one with `SoulbringeVC.exe`), for example `C:\Program Files (x86)\Steam\steamapps\common\Soulbringer`.
3. Double-click **`install.bat`**.
4. In the game's launcher, pick your monitor's **native resolution** and leave **EAX off** (EAX still works through DSOAL).
5. Play. If EAX is working, "EAX 2.0 on (DSOAL)" shows at the top for 10 seconds.

Don't set a Windows compatibility mode on the game's exe: DXWrapper takes care of that.

**Updating:** back up your `SoulbringerModern.ini`, extract the new zip over the old one, and run `install.bat` again. Older versions bundled DDrawCompat, which caused crashes in this game; `install.bat` replaces it with DXWrapper.

**Uninstall:** run **`uninstall.bat`**. It restores the game's renderer and removes what `install.bat` added. Files you had before are never touched.

## Settings

Edit **`SoulbringerModern.ini`** in the game folder; every option is explained inside. The ones you're most likely to change:

| Setting | Default | What it does |
|---|---|---|
| `[Display] Widescreen` | `1` | `0` = original stretched picture |
| `[Display] MaxAspect` | `0` | limit very wide screens, e.g. `16:9` or `21:9` |
| `[Interface] Hud` | `split` | HUD layout: `split`, `right`, `center` or `stretched` |
| `[Interface] CursorSize` | `200` | cursor size in percent |
| `[Text] Size` | `200` | text size in percent |
| `[Fonts] All` | `Sharp` | `Original` = the game's own letters |

The game's display settings (v-sync, 60 FPS limit, borderless fullscreen) are in `dxwrapper.ini`; they're already set up and don't need changing.

### HD textures

The textures are not included. Get the [HD Textures pack](https://www.nexusmods.com/soulbringer/mods/2) by HelloKittyDeathMachine from Nexus Mods and copy its **`hd`** and **`hd_b16`** folders into the **`HDTextures`** folder in your game folder. Don't copy the pack's DLLs. That's all; `[Textures]` in the ini has the options (including experimental compression that saves memory).

## Troubleshooting

If something looks wrong, set `[Debug] Stock=1` in `SoulbringerModern.ini`. That turns every enhancement off. If the problem goes away, the ini file lists finer switches to narrow it down.

Keep the save folders in `data\save\`; the game can't save without them.

## Known issues

- Only 4K at 16:9 has been play-tested; ultrawide screens are untested.
- Very large text can be cut off in fixed panels such as the options menu.
- HD textures have only been played in the first areas.

Crashes found while play-testing are recorded in [docs/KNOWN_CRASHES.md](docs/KNOWN_CRASHES.md).

## For developers

Build with **LLVM** (clang, lld-link, llvm-dlltool) and **Python 3**: `./build.sh` builds the DLL, `./make_release.sh` packs the zip, `python3 tests/replay/replay.py` runs the tests (set `CC=clang` on Windows). GitHub Actions builds every push; a `v<version>` tag creates a draft release.

Start with [CLAUDE.md](CLAUDE.md), then [docs/DEVLOG.md](docs/DEVLOG.md), [docs/ROADMAP.md](docs/ROADMAP.md) and [tests/README.md](tests/README.md).

<details>
<summary>Supported game files</summary>

| File | SHA-256 |
|---|---|
| `SoulbringeVCnoeax.exe` | `4816ee96b7077b5f4ad2f1bb43cc60a95d073bbf02aef7be09f241ae0cc5c304` |
| `SoulbringeVC.exe` | `57c2d217d51ae21d4f267a96b6d0d872a21081024a5fe8332383d4dd264c75e9` |
| `D3d7Lib.dll` (original renderer) | `a76cdfb79a4a238d117ab599f8b6834e187b19617986192ee660de2b4a87152b` |

</details>

## Legal

This project contains **no game code, art or data** and only works with a legally owned copy of Soulbringer. Soulbringer is © its respective rights holders. Not affiliated with or endorsed by them, GOG or Valve.

## Credits

- Written by Claude (Anthropic), directed and play-tested by the repository owner. Inspired by [requiem-modern](https://github.com/xkaliva0/requiem-modern).
- [DXWrapper](https://github.com/elishacloud/dxwrapper) by Elisha Riedlinger, bundled unmodified.
- [DSOAL](https://github.com/kcat/dsoal) and [OpenAL Soft](https://github.com/kcat/openal-soft) by Chris Robinson (kcat) and contributors (GNU LGPL), bundled unmodified; source with each release.
- Fonts (SIL Open Font License): [Cardo](https://scholarsfonts.net/cardofnt.html) by David J. Perry, [Montserrat](https://github.com/JulietaUla/Montserrat) by the Montserrat Project Authors, [Eagle Lake](https://fonts.google.com/specimen/Eagle+Lake) by Astigmatic (bundled as "Soulbringer Uncial"), [MedievalSharp](https://fonts.google.com/specimen/MedievalSharp) by wmk69; Soulbringer Text and Soulbringer Credits, upscaled from the game's own fonts.
- HelloKittyDeathMachine for the [HD Textures](https://www.nexusmods.com/soulbringer/mods/2) pack, whose format the HD textures build on.
- GOG for the 2012 compatibility patch shipped with the game.
- Banner: original artwork for this project.
