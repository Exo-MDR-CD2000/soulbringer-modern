<p align="center"><img src="docs/banner.png" alt="Soulbringer Modern" width="100%"></p>

# Soulbringer Modern

A mod that makes **Soulbringer** (Gremlin Interactive / Infogrames, 2000) run well on modern Windows PCs and widescreen monitors. It's a small drop-in DLL for your own copy of the game; the game's files are not modified.

**Latest release:** 0.3.0 on the [Releases](https://github.com/Exo-MDR-CD2000/soulbringer-modern/releases) page · [What's new](CHANGELOG.md) · Tested at 4K (3840 × 2160, 16:9)

> **Windows 11 users:** turn off **Smart App Control** before playing (**Windows Security** → **App & browser control** → **Smart App Control settings** → **Off**). It blocks the game's own files (GOG's `patch.dll` and the original renderer `D3d7Lib_orig.dll`, "we can't confirm who published ..."), so the game cannot start its renderer while it is on. On some Windows 11 versions it can't be turned back on without resetting Windows.

## Features

- **Widescreen** at the correct proportions (16:9, 16:10, 21:9…); the pre-rendered videos stay 4:3
- **Widescreen menus** *(experimental)*: ten of the game's eleven full-screen menus fill a 16:9 screen (the map stays 4:3), and an unstretched **HUD** (five layouts, among them an experimental native 16:9 HUD)
- **Larger, sharper text**: every font redrawn at high resolution, with fixes for letter spacing on wide screens
- **Movement trail** *(experimental, next release)*. Enable SharpMovementTrail under Fixes in the launcher or F10, then click a destination. It defaults to off and works independently of SharpCursor.
- **Clean texture edges** *(experimental, next release)*. Enable `TextureEdges` under `Fixes` to remove thin lines along the edges of some world textures, such as the ropes beside the start bridge. Off by default.
- **Character textures** *(experimental, next release)*. Under `Fixes` in the launcher or F10, enable `SharpPlayer` or `SharpNPCs` to sharpen enlarged textures independently. Both default to off.
- **Brightness keys you can see** *(next release)*. The game's F2 (darker) and F3 (brighter) now show a band at the top with the level, step gently when held, stay between 10 and 300 % and are kept between starts; also the `Brightness` slider under Interface in the launcher or F10 menu (`[Display] Brightness`).
- **HUD that fades or hides** *(experimental, next release)*. Lower `HUD opacity` under Interface in the launcher or F10 menu (`[Interface] HudOpacity`, percent): in play the HUD turns see-through (or, at 0, hides) while the mouse is away and solid again when the mouse moves over it, a fight starts or health is low. `HUD fade time` (`HudFadeTime`) makes the fade quicker or slower.
- **Sharp animated cursors and compass** *(experimental, next release)*. Enable `SharpCursor` or `HudCompass` under `Fixes` in the launcher or F10 menu. Cursor size and the click position stay unchanged. The compass now stays sharp as it turns.
- **Sharp Options controls** *(experimental, next release)*. Enable `OptionsScreen` under `Fixes` for sharp sliders and buttons, vertically aligned values and resolution-scaled press movement. All three experimental switches above default to off.
- **Sharp Quit and Load confirmation boxes** *(experimental, next release)*. Pressing Yes or No dims its light and lowers the label. Enabled by default. Set `[Fixes] DialogBoxes=0` for the original appearance.
- **Sharper HUD**, whole long item descriptions and a **draggable description scroll bar** *(experimental)*
- **Clearer conversation replies** *(experimental)*: the chosen reply is underlined and pointed at by the game's own hand, the others dimmed
- **Its own launcher** *(experimental)*: `SoulbringerModern.exe` picks the monitor, resolution and display mode, shows every setting in tabs and checks the install; the game's own launcher keeps working
- **In-game settings menu** on **F10** *(experimental)*: change the mod's settings while you play, with keyboard or mouse; most apply at once
- **Mouse and camera speed** for large screens (the game's cursor crawls at 4K otherwise)
- **EAX audio** through the bundled [DSOAL](https://github.com/kcat/dsoal)
- **HD textures** *(in testing)* from a texture pack you add
- **Full color textures** *(experimental, off)*: `[Textures] FullColor=1` shows the game's own textures without the compression it applies to them
- Fixes for bugs in the game itself, such as the ferryman Allis's path at the start
- Bundled **[DXWrapper](https://github.com/elishacloud/dxwrapper)**, set up for Soulbringer, which most PCs need to run the game

## Requirements

- Soulbringer from **GOG** or **Steam** (the same build)
- Windows 10 or 11 (tested on Windows 10; on Windows 11 see the notice above)
- For EAX: the [Microsoft Visual C++ Redistributable, x86](https://aka.ms/vs/17/release/vc_redist.x86.exe) (`install.bat` tells you if it's missing)

## Install

1. Download the zip from [Releases](https://github.com/Exo-MDR-CD2000/soulbringer-modern/releases).
2. Extract it into your Soulbringer folder (the one with `SoulbringeVC.exe`).
3. Double-click **`install.bat`**. Under `C:\Program Files (x86)` it asks for administrator rights; say yes.
4. Start the game with **`SoulbringerModern.exe`** in the game folder, the mod's own launcher *(experimental)*. On its first start it finds the game's DirectX 7 renderer and your monitor's native resolution by itself; choose the monitor and display mode if you like, look through the mod's settings in its tabs, and press **Play**.
5. With EAX working, a banner "EAX 2.0 on" with a DSOAL tag shows at the top for 5 seconds (`[Sound] EaxNotice` sets how long, `0` = never).
6. GOG Galaxy and Steam start the game's own launcher; to start ours from them, add `SoulbringerModern.exe` as another executable of the game (GOG Galaxy: the game's **Manage installation** → **Configure**) or as a non-Steam game (Steam: **Add a Non-Steam Game to My Library**). The game's own launcher (`Soulbringer.exe`) still works with the mod: there, pick a renderer whose name starts with **`Dx7:`** (not `Dx6:`), your monitor's native resolution, and EAX **off** (EAX still works through DSOAL).

Don't set a Windows compatibility mode on the game's exe.

**Updating:** back up your `SoulbringerModern.ini`, extract the new zip over the old one and run `install.bat` again. Settings that moved to another section are not read in their old place: use the new ini, or set them again (see [CHANGELOG.md](CHANGELOG.md)).

**Uninstall:** run **`uninstall.bat`**; it also removes `SoulbringerModern.exe`. Files you had before are never touched.

## Settings

The mod comes preconfigured for 16:9 screens; on other screens the defaults work too, but you may want to adjust the HUD and text size.

Press **F10** in the game *(experimental)* to open the settings menu: tabs Graphics, Interface, Text, Font fixes, Fixes, HUD fixes, Textures, Sound and About, with keyboard and mouse. Each change is saved at once; settings marked "next start" apply when the game starts again. The Graphics tab also changes DXWrapper's anti-aliasing, anisotropic filtering, v-sync and FPS counter in `dxwrapper.ini`.

Or edit **`SoulbringerModern.ini`** in the game folder; every option is explained inside, and `SETTINGS.txt` lists each one with its default. Most experimental settings are on by default and can be turned off one by one. The ones you're most likely to change:

| Setting | Default | What it does |
|---|---|---|
| `[Display] Mode` | `borderless` | `borderless`, `windowed` or `exclusive` |
| `[Display] Monitor` | (empty) | the monitor the game opens on, e.g. `DISPLAY2`; empty = the main monitor |
| `[Display] MaxAspect` | `0` | limit very wide screens, e.g. `16:9` or `21:9` |
| `[Interface] Hud` | `extended` | `extended` (experimental native 16:9 HUD; narrower screens get `right`), `split`, `right`, `center` or `stretched` |
| `[Interface] CursorSize` | `100` | cursor size in percent (suggested 200 at 4K) |
| `[Interface] MouseSpeed` | `100` | mouse speed in percent (suggested 200 at 4K); `MouseSpeedFollowsScreen=1` scales it with the screen height |
| `[Interface] CameraSpeed` | `100` | how fast the camera turns with the right button held, in percent |
| `[Text] Preset` | `Custom` | every text size for your screen at once: `FHD` (1080p), `QHD` (1440p), `UHD` (4K), `Original`; `Custom` = your own sizes |
| `[Text] Size` | `100` | with `Custom`: text size in percent |
| `[Fonts] All` | `Sharp` | `Original` = the game's own letters |

### DXWrapper

The game's old DirectX 7 graphics need a wrapper on modern Windows, so the zip bundles [DXWrapper](https://github.com/elishacloud/dxwrapper) (installed only if the game folder has no `ddraw.dll`). Its settings in `dxwrapper.ini` (v-sync, 60 FPS limit, one CPU core) are already set up for Soulbringer; leave them as they are, apart from the four on the menu's Graphics tab.

### HD textures

The textures are not included. With the [HD Textures pack](https://www.nexusmods.com/soulbringer/mods/2) by HelloKittyDeathMachine: copy its **`hd`** and **`hd_b16`** folders into the **`HDTextures`** folder in your game folder (not the pack's DLLs) and start the game. Textures are compressed once and cached in `SoulbringerModern\texture_cache` (safe to delete), so an area loads slower the first time. `[Textures]` in the ini has the options (menus/world, compression, larger packs, `MaxSize=1024` for laptops). To make your own pack, see `[Debug] TextureDump` in the ini and [docs/OWN_TEXTURE_PACK_PLAN.md](docs/OWN_TEXTURE_PACK_PLAN.md).

## Troubleshooting

- **A virus scanner flags `SoulbringerModern.exe`:** it is unsigned (like the game's own files); it starts only the game, has no network access and needs no administrator rights. Compare its SHA-256 with the release notes, and if it matches, allow it; tell us on the issue tracker.
- **`install.bat` does nothing:** use 0.2.4 or later, extract the whole zip first (not from inside it), and if Windows says "Windows protected your PC", choose **More info** → **Run anyway**.
- **Windows 11 blocks a DLL:** turn off Smart App Control (see the notice at the top).
- **The game closes at once on start, but a new copy of the game works:** Windows has probably stored a compatibility fix for that folder (it can do this by itself after a crash, and reinstalling does not remove it). Untick everything in the exe's Properties → Compatibility; if it still closes, look in `regedit` under `HKEY_CURRENT_USER` and `HKEY_LOCAL_MACHINE` → `Software\Microsoft\Windows NT\CurrentVersion\AppCompatFlags\Layers` for values named after `SoulbringeVCnoeax.exe` or `Soulbringer.exe` in your game folder (for example `DWM8And16BitMitigation`) and delete them, or move the game to another folder.
- **No widescreen, menus stretched:** the launcher is probably on a `Dx6:` renderer; pick a `Dx7:` one (Install, step 4).
- **Something looks wrong:** set `[Debug] Stock=1`, which turns every enhancement off. If that helps, turn the experimental settings (`[FontFixes]`, `[Fixes]`, `[Interface] DragScrollBar`, `ChoiceHighlight`) off one by one to find the cause; the ini says what each one does.
- **Characters find their way oddly:** try `[Fixes] PathfindingFix=0`.
- **Out of memory with HD textures:** raise `[Textures] ReserveMB`, and leave `FullColor=0`.
- **Reporting a problem:** set `[Debug] Log=1`, play until it happens and attach the newest log from `SoulbringerModern\logs\`, then set it back to 0. The log has your PC's specs but no personal information (user and computer names are hidden).
- Keep the save folders in `data\save\`; the game can't save without them.

## Known issues

- Only 4K at 16:9 has been play-tested; ultrawide is untested.
- Very large text can be cut off in fixed panels such as the options menu.
- HD textures have only been played in the first areas.
- **Exclusive fullscreen** (`[Display] Mode=exclusive`): don't alt-tab or minimise, the game can crash on return ([docs/KNOWN_CRASHES.md](docs/KNOWN_CRASHES.md) #3); the screen also changes resolution for the intro videos. Use borderless (the default) or windowed instead.

## For developers

Build with **LLVM** (clang, lld-link, llvm-dlltool) and **Python 3**: `./build.sh` builds the DLL, `./make_release.sh` packs the zip, `python3 tests/replay/replay.py` runs the tests (`CC=clang` on Windows). Start with [CLAUDE.md](CLAUDE.md), then [docs/DEVLOG.md](docs/DEVLOG.md), [docs/ROADMAP.md](docs/ROADMAP.md) and [tests/README.md](tests/README.md); plans are in `docs/*_PLAN.md`.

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
