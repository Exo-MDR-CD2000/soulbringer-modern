<p align="center"><img src="docs/banner.png" alt="Soulbringer Modern" width="100%"></p>

# Soulbringer Modern

A mod that makes **Soulbringer** (Gremlin Interactive / Infogrames, 2000) run well on modern Windows and widescreen monitors. It is a drop-in DLL for your own copy of the game; the game's files are not modified.

**Latest release:** 0.3.2 on the [Releases](https://github.com/Exo-MDR-CD2000/soulbringer-modern/releases) page · [What's new](CHANGELOG.md) · Tested at 4K (3840 × 2160, 16:9)

> **Windows 11:** turn off **Smart App Control** (Windows Security → App & browser control → Smart App Control settings → Off). It blocks the game's own unsigned files, so the game cannot start. On some versions it can't be turned back on without resetting Windows.

## Features

- **Widescreen** at the correct proportions (16:9, 16:10, 21:9…); the videos stay 4:3
- **Widescreen menus** *(experimental)*: ten of the eleven full-screen menus fill 16:9 (the map stays 4:3), and an unstretched **HUD** in five layouts, including a native 16:9 HUD
- **Larger, sharper text**: every font redrawn at high resolution, with letter-spacing fixes
- **Its own launcher** *(experimental)*: `SoulbringerModern.exe` picks monitor, resolution and display mode, shows every setting and checks the install; its Saves tab deletes saves (the game itself cannot)
- **Voices in another language** *(experimental)*: play a retail copy's French, German, Italian, Spanish or Dutch voices (copy them in yourself; `[Interface] Voices`)
- **In-game settings menu** on **F10** *(experimental)*: most changes apply at once
- **Subtitle language**: all the game's text and subtitles in English, French, German, Italian, Spanish or Dutch (`[Interface] Subtitles`); the voices are English unless you add a retail dub (Voices, above)
- **Mouse and camera speed** for large screens
- **EAX audio** through the bundled [DSOAL](https://github.com/kcat/dsoal)
- **HD textures** *(in testing)* from a texture pack you add; **full color textures** *(experimental, off)*
- **Sharper HUD**, whole long item descriptions, a draggable description scroll bar and clearer conversation replies *(experimental)*
- Fixes for bugs in the game itself, such as the ferryman Allis's path at the start
- Bundled **[DXWrapper](https://github.com/elishacloud/dxwrapper)**, set up for Soulbringer

**Next release** (in [CHANGELOG.md](CHANGELOG.md)):
- **Brightness keys you can see**: F2/F3 show the level in a band at the top, step gently, stay within 10-300 % and are remembered (`[Display] Brightness`)
- **HUD that fades or hides** while the mouse is away *(experimental, off)*: `HudOpacity`, `HudFadeTime`
- **Sharp Quit and Load boxes** *(experimental, on)*: `[Fixes] DialogBoxes`
- **Sharper movement trail, characters, cursor, compass and Options screen**, and clean texture edges *(experimental, off)*: `SharpMovementTrail`, `SharpPlayer`, `SharpNPCs`, `SharpCursor`, `HudCompass`, `OptionsScreen`, `TextureEdges`

## Requirements

- Soulbringer from **GOG** or **Steam** (the same build)
- Windows 10 or 11 (tested on 10)
- For EAX: the [Visual C++ Redistributable, x86](https://aka.ms/vs/17/release/vc_redist.x86.exe) (`install.bat` tells you if it's missing)

## Install

1. Download the zip from [Releases](https://github.com/Exo-MDR-CD2000/soulbringer-modern/releases) and extract it into your Soulbringer folder (the one with `SoulbringeVC.exe`).
2. Run **`install.bat`** (allow administrator rights if asked).
3. Start the game with **`SoulbringerModern.exe`**, pick the monitor and display mode if you like, and press **Play**. With EAX working, an "EAX 2.0 on" banner shows for 5 seconds.

GOG Galaxy and Steam start the game's own launcher. **Steam:** in the game's **Properties** → **General** → **Launch Options**, enter `"<game folder>\SoulbringerModern.exe" %command%` (for example `"D:\SteamLibrary\steamapps\common\Soulbringer\SoulbringerModern.exe" %command%`): Play then starts our launcher, and Steam still counts your playtime. **GOG Galaxy:** add `SoulbringerModern.exe` as another executable (**Manage installation** → **Configure**). The game's own launcher still works: pick a **`Dx7:`** renderer, your native resolution and EAX **off**. Don't set a Windows compatibility mode on the game's exe.

**Updating:** back up `SoulbringerModern.ini`, extract the new zip over the old one, run `install.bat` again. **Uninstall:** run `uninstall.bat`; files you had before are never touched.

## Settings

The defaults suit 16:9 screens. Press **F10** in the game, use the launcher's tabs, or edit **`SoulbringerModern.ini`** (every option is explained inside; `SETTINGS.txt` lists them all). The ones you're most likely to change:

| Setting | Default | What it does |
|---|---|---|
| `[Display] Mode` | `borderless` | `borderless`, `windowed` or `exclusive` |
| `[Display] Monitor` | (empty) | e.g. `DISPLAY2`; empty = the main monitor |
| `[Interface] Hud` | `extended` | `extended` (native 16:9), `split`, `right`, `center` or `stretched` |
| `[Interface] CursorSize`, `MouseSpeed` | `100` | percent (200 suits 4K) |
| `[Interface] CompassSize` | `100` | the compass in percent of its original size (135 = the larger one 16:9 had before) |
| `[Text] Preset` | `Custom` | all text sizes at once: `FHD`, `QHD`, `UHD`, `Original` |
| `[Fonts] All` | `Sharp` | `Original` = the game's own letters |

**DXWrapper** is installed only if the game folder has no `ddraw.dll`; its `dxwrapper.ini` is set up for Soulbringer, so leave it as it is apart from the F10 Graphics tab.

**HD textures** are not included. With the [HD Textures pack](https://www.nexusmods.com/soulbringer/mods/2) by HelloKittyDeathMachine, copy its `hd` and `hd_b16` folders (not its DLLs) into `HDTextures` in the game folder. The first visit to an area is slower while textures are cached. Character portraits keep the game's own look unless you turn on `[Textures] Portraits`; the HUD has its own switch, `[Textures] Hud`, and the extended HUD is made in HD from the pack (artists can supply their own, see `HDTextures\README.txt`). Options are under `[Textures]`; to make your own pack, see [docs/OWN_TEXTURE_PACK_PLAN.md](docs/OWN_TEXTURE_PACK_PLAN.md).

## Languages

- **Text and subtitles**: the GOG and Steam releases include the game's text in English, French, German, Italian, Spanish and Dutch. Choose one with `[Interface] Subtitles`.
- **Voices (dubs)**: the GOG and Steam releases have English voices only. Their `data\wavs\vo` folder also has empty folders for the five other languages. The mod includes no voices. If you own a retail copy in another language, copy its `data\wavs\vo\<language>` folder into your game and choose it with `[Interface] Voices`; any line the folder lacks plays in English. Use the same language for Subtitles, so the subtitles match what is spoken.
- **Tested so far**: of the other languages' dubs, only the Spanish retail one.

## Troubleshooting

- **Virus scanner flags `SoulbringerModern.exe`:** it is unsigned, starts only the game and has no network access. Compare its SHA-256 with the release notes.
- **`install.bat` does nothing:** extract the whole zip first; on "Windows protected your PC" choose **More info** → **Run anyway**.
- **The game closes at once, but a fresh copy works:** Windows stored a compatibility fix. Untick everything under the exe's Properties → Compatibility, or delete its values under `Software\Microsoft\Windows NT\CurrentVersion\AppCompatFlags\Layers` (HKCU and HKLM).
- **No widescreen, menus stretched:** pick a `Dx7:` renderer in the game's launcher.
- **Something looks wrong:** `[Debug] Stock=1` turns every enhancement off; then turn the experimental settings off one by one.
- **Characters find their way oddly:** try `[Fixes] PathfindingFix=0`.
- **Out of memory with HD textures:** raise `[Textures] ReserveMB` and keep `FullColor=0`.
- **Reporting a problem:** set `[Debug] Log=1`, reproduce it, and attach the newest log from `SoulbringerModern\logs\` (no personal information).
- Keep the save folders in `data\save\`; the game can't save without them.

## Known issues

- Supported screen shapes: 4:3 and 16:9 (play-tested at 4K). On a 21:9 screen, choose the 16:9 resolution of the same height (3440x1440 → 2560x1440); borderless shows it with black bars. Ultrawide is untested.
- Very large text can be cut off in fixed panels such as the options menu.
- HD textures are played only in the first areas.
- The Steam overlay (Shift+Tab) does not open in game when the game is started through our launcher.
- **Exclusive fullscreen:** don't alt-tab or minimise, the game can crash ([KNOWN_CRASHES](docs/KNOWN_CRASHES.md) #3). Use borderless (the default) or windowed.

## For developers

Build with **LLVM** (clang, lld-link, llvm-dlltool) and **Python 3**: `./build.sh` builds, `./make_release.sh` packs the zip, `python3 tests/replay/replay.py` runs the tests (`CC=clang` on Windows). Start with [CLAUDE.md](CLAUDE.md), then [docs/DEVLOG.md](docs/DEVLOG.md), [docs/ROADMAP.md](docs/ROADMAP.md) and [tests/README.md](tests/README.md).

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
- Extended HUD art (`SoulbringerModern\hud`): made for this project by rearranging pixels of the game's original HUD textures.
- GOG for the 2012 compatibility patch shipped with the game.
- UCyborg, whose Better DirectX Compatibility Patch showed that the game's own pathfinding gets Allis's path right (`[Fixes] PathfindingFix`).
- Banner: original artwork for this project.
