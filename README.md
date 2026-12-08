<p align="center"><img src="docs/banner.png" alt="Soulbringer Modern" width="100%"></p>

# Soulbringer Modern

A mod that makes **Soulbringer** (Gremlin Interactive / Infogrames, 2000) run well on modern Windows PCs and widescreen monitors. It's a small drop-in DLL for your own copy of the game; the game's files are not modified.

**Latest release:** 0.2.4 on the [Releases](https://github.com/Exo-MDR-CD2000/soulbringer-modern/releases) page · [What's new](CHANGELOG.md) · Tested at 4K (3840 × 2160, 16:9)

## Features

- **Widescreen** at the correct proportions (16:9, 16:10, 21:9…)
- **Menus at their original 4:3 shape**, and a **HUD** that isn't stretched (five layouts, among them an experimental native 16:9 HUD)
- **Larger, sharper text**: every font redrawn at high resolution
- **EAX audio** (reverb that changes with the place) through the bundled [DSOAL](https://github.com/kcat/dsoal)
- **HD textures** *(in testing)* from a texture pack you add
- Larger mouse cursor, square conversation portraits
- **Sharper HUD** *(experimental)*: the HUD's orbs and tiles drawn without the game's blur and one-texel gaps, also on the inventory and character screens (`[Fixes] HudOrbTops`, `HudTexels`, `MenuHudOrbs`; the compass and the quit/load box too with `HudCompass=1`, `DialogBoxes=1`, off by default)
- **Long text** *(experimental)*: long item descriptions drawn whole and inside their box at high resolutions (`[Fixes] LongText`)
- **Draggable scroll bar** *(experimental)*: hold and drag the item description's scroll bar; the text follows a line at a time (`[Interface] DragScrollBar`, grab distance `DragGrabMargin`). The thumb no longer vanishes behind a black box one line down, a slip in the original game (`[Fixes] ScrollThumbOnTop`)
- **Font fixes** *(experimental, all in `[FontFixes]`, sorted by font)*: for all fonts, labels and other one-line text keep the game's letter spacing on wide screens instead of crowding together (`WideTextLines`), and so do item descriptions, wrapped at the width their box has on screen (`DescriptionSpacing`); every letter of enlarged text is the same height on one line, also at sizes like 250 (`EvenLetterHeights`); Menu font: letters with long strokes (f, j) no longer leave gaps in menu and conversation text (`MenuSpacing`); Interface font: even gaps in stats, numbers and HUD move labels (`InterfaceSpacing`); Names and Tooltips fonts: even gaps in tooltips, place names, names and messages (`NamesTooltipsSpacing`)
- Bundled **[DXWrapper](https://github.com/elishacloud/dxwrapper)**, set up for Soulbringer, which most PCs need to run the game

The pre-rendered videos stay 4:3; in-game cutscenes are widescreen.

## Requirements

- Soulbringer from **GOG** or **Steam** (both are the same build)
- Windows (tested on Windows 10)
- For EAX: the [Microsoft Visual C++ Redistributable, x86](https://aka.ms/vs/17/release/vc_redist.x86.exe) (most gaming PCs already have it; `install.bat` tells you if it's missing)

## Install

1. Download the zip from [Releases](https://github.com/Exo-MDR-CD2000/soulbringer-modern/releases).
2. Extract it into your Soulbringer folder (the one with `SoulbringeVC.exe`), for example `C:\Program Files (x86)\Steam\steamapps\common\Soulbringer`.
3. Double-click **`install.bat`**. Under `C:\Program Files (x86)` Windows asks for administrator rights; say yes, and the installer continues in a new window.
4. In the game's launcher, pick your monitor's **native resolution** and leave **EAX off** (EAX still works through DSOAL).
5. Play. If EAX is working, "EAX 2.0 on (DSOAL)" shows at the top for 10 seconds.

Don't set a Windows compatibility mode on the game's exe: DXWrapper takes care of that.

**Updating:** back up your `SoulbringerModern.ini`, extract the new zip over the old one, and run `install.bat` again. Older versions bundled DDrawCompat, which caused crashes in this game; `install.bat` replaces it with DXWrapper.

**Uninstall:** run **`uninstall.bat`**. It restores the game's renderer and removes what `install.bat` added. Files you had before are never touched.

## Settings

Edit **`SoulbringerModern.ini`** in the game folder; every option is explained inside. It is grouped by area: `[Display]`, `[Interface]`, `[Text]` (sizes), `[Fonts]` (which font), `[FontFixes]` (letter spacing and placement, sorted by font), `[Textures]` (HD textures), `[Sound]` (the EAX message), `[Fixes]` (bugs in the game) and `[Debug]` (troubleshooting; leave as shipped). `dist/SETTINGS.txt` (`SETTINGS.txt` in the zip) lists every setting with its default. The ones you're most likely to change:

| Setting | Default | What it does |
|---|---|---|
| `[Display] Widescreen` | `1` | `0` = original stretched picture |
| `[Display] MaxAspect` | `0` | limit very wide screens, e.g. `16:9` or `21:9` |
| `[Interface] Hud` | `split` | HUD layout: `split`, `right`, `extended` (experimental: a native 16:9 HUD, the bottom bar extended across the whole screen; its art is in `SoulbringerModern\hud`), `center` or `stretched` |
| `[Interface] CursorSize` | `100` | cursor size in percent (100 = the game's own; suggested 200 at 4K) |
| `[Interface] DragScrollBar` | `1` | experimental: drag the item description's scroll bar; `0` = the game's bar (a line per click) |
| `[Interface] DragGrabMargin` | `8` | how near the scroll thumb a press still grabs it (px at 1080p); `2` = only on the thumb |
| `[Fixes] ScrollThumbOnTop` | `1` | experimental: the scroll thumb no longer vanishes behind a black box one line down (original game slip) |
| `[Text] Size` | `100` | text size in percent (100 = the game's own; suggested 200 at 4K, 150 at 1440p) |
| `[Fonts] All` | `Sharp` | `Original` = the game's own letters |

The game's display settings (v-sync, 60 FPS limit, one CPU core, DPI) are in `dxwrapper.ini`; they're already set up and don't need changing.

### HD textures

Soulbringer Modern can replace the game's textures with versions four times larger. The textures are not included.

**Using the Nexus Mods pack:**
1. Download the [HD Textures pack](https://www.nexusmods.com/soulbringer/mods/2) by HelloKittyDeathMachine.
2. Copy its **`hd`** and **`hd_b16`** folders into the **`HDTextures`** folder in your game folder (or keep them elsewhere and set `[Textures] PackDir`). Don't copy the pack's DLLs.
3. Start the game. `[Textures]` in the ini turns them on or off for menus/HUD and the world, and `Compress` (on by default) keeps them compressed: less memory and much shorter loading pauses. Each texture is compressed once and kept in `SoulbringerModern\texture_cache` (up to ~1.6 GB for the whole pack; delete it any time), so the first visit to an area loads slower than later ones. Packs with larger textures (2048 or 4096) work too: `MaxSize` (default 2048) sets the largest, and larger files are scaled down to it. At 2048 they use about 400 MB more memory and the cache grows to about 2 MB per texture (~6.4 GB for a whole pack); use `1024` on laptops and integrated graphics, or to keep memory and disk use as with today's pack.

**Making your own pack (advanced):**
1. Set `[Debug] TextureDump=1` and play. Every texture the game loads is saved once to `SoulbringerModern\texture_dump\` as `<hash>.raw`, with `index.txt` listing each one's size and format (a full playthrough is about 400 MB).
2. Upscale each texture to **4× its size** (256 × 256 becomes 1024 × 1024) in the **same pixel format** and keep the file name:
   - 1 byte per pixel (8-bit colour indices; the colours are in the `palette_<id>.raw` files) goes to `HDTextures\hd\<hash>.raw`
   - 2 bytes per pixel (16-bit A1R5G5B5) goes to `HDTextures\hd_b16\<hash>.raw`
3. Set `TextureDump=0` again.

There's no upscaling tool in this project yet; you'll need your own (plans in [docs/OWN_TEXTURE_PACK_PLAN.md](docs/OWN_TEXTURE_PACK_PLAN.md)). The dumped and upscaled files are the game's art: keep them for your own use.

## Troubleshooting

If double-clicking `install.bat` seems to do nothing: 0.2.3 and earlier stopped at once in folders such as `C:\Program Files (x86)\...` (fixed in 0.2.4). Otherwise, check that you extracted the whole zip into the game folder (starting `install.bat` from inside the zip doesn't work). If Windows shows "Windows protected your PC", choose **More info** -> **Run anyway**; or before extracting, right-click the zip -> **Properties** -> tick **Unblock**. To read any message, open a Command Prompt in the game folder and type `install.bat`.

**Windows 11: "Part of this app has been blocked ... we can't confirm who published `D3d7Lib_orig.dll`"** (or `patch.dll`): that is Smart App Control, which blocks DLLs without a publisher signature. It blocks the game's own files too (`patch.dll` is GOG's, `D3d7Lib_orig.dll` is the game's original renderer), so the game cannot load its renderer while it is on. Turn it off in **Windows Security** -> **App & browser control** -> **Smart App Control settings** -> **Off**; on some Windows 11 versions it cannot be turned on again without resetting Windows. Confirmed by a Windows 11 player (2026-12-07): with it off, 0.2.4 installs and runs.

If something looks wrong, set `[Debug] Stock=1` in `SoulbringerModern.ini`. That turns every enhancement off. If the problem goes away, the ini file lists finer switches to narrow it down.

To report a problem, set `[Debug] Log=1`, play until it happens, and attach the newest log from `SoulbringerModern\logs\` in the game folder. Set it back to 0 afterwards. The log lists your PC's specs (Windows version, CPU, memory, graphics card, display) but no personal information: your user and computer names are replaced by `<user>` and `<pc>`.

Keep the save folders in `data\save\`; the game can't save without them.

The 10-second EAX message at the start only appears with DSOAL installed; `[Sound] EaxNotice=0` turns it off. If the game runs out of memory with HD textures, raise `[Textures] ReserveMB`.

If you used an ini from an earlier version, settings that moved section are not read in their old place: replace your ini with the one in the zip, or set them again where the new one has them (see CHANGELOG.md).

`[Fixes] PathfindingFix=1` (experimental, on by default) undoes the pathfinding change of the GOG/Steam version's `patch.dll`, so the ferryman Allis walks down the road with you at the start instead of around his hut. If characters find their way oddly or the game crashes near moving characters, try `PathfindingFix=0`.

If a HUD piece looks wrong (out of place, wrong colour, missing), turn the experimental HUD fixes off one by one in `[Fixes]`: `HudOrbTops=0` (the orb tops above the bar), `HudTexels=0` (the HUD's tiles), `MenuHudOrbs=0` (the bar's orbs on the inventory and character screens).

If a label or other line of text sits in the wrong place on a menu or the HUD, try `[FontFixes] WideTextLines=0` (experimental) and tell us where; for item descriptions, `[FontFixes] DescriptionSpacing=0`.
If the item description's scroll bar misbehaves (clicks taken, the text jumping), try `[Interface] DragScrollBar=0`; if a black box or line shows in its track, `[Fixes] ScrollThumbOnTop=0` and tell us.
If letters of the menu font overlap badly or are cut off, try `[FontFixes] MenuSpacing=0` (experimental); for the interface font (stats, numbers, HUD labels), `[FontFixes] InterfaceSpacing=0`. If letters of enlarged text look stretched or blurry, try `[FontFixes] EvenLetterHeights=0`. If letters of tooltips, place names or messages overlap or sit too far apart, try `[FontFixes] NamesTooltipsSpacing=0`.

## Known issues

- Only 4K at 16:9 has been play-tested; ultrawide screens are untested.
- Very large text can be cut off in fixed panels such as the options menu.
- HD textures have only been played in the first areas.
- Borderless (the default) and windowed are new and tested on one PC (4K, two monitors). With `[Display] Mode=exclusive` the screen changes resolution for the intro videos and again at the main menu (DXWrapper's own fullscreen).
- **Exclusive fullscreen: don't alt-tab, press the Windows key or minimise.** In exclusive fullscreen (`[Display] Mode=exclusive`, or `LoadPlugins = 0` in `dxwrapper.ini`) the game can crash when you return to it, also with DXWrapper's default settings ([docs/KNOWN_CRASHES.md](docs/KNOWN_CRASHES.md) #3). To switch to other programs while playing, use `Mode=borderless` (the default) or `Mode=windowed`.

Crashes found while play-testing are recorded in [docs/KNOWN_CRASHES.md](docs/KNOWN_CRASHES.md).

## For developers

Build with **LLVM** (clang, lld-link, llvm-dlltool) and **Python 3**: `./build.sh` builds the DLL, `./make_release.sh` packs the zip, `python3 tests/replay/replay.py` runs the tests (set `CC=clang` on Windows). GitHub Actions builds every push; a `v<version>` tag publishes a release.

Start with [CLAUDE.md](CLAUDE.md), then [docs/DEVLOG.md](docs/DEVLOG.md), [docs/ROADMAP.md](docs/ROADMAP.md) and [tests/README.md](tests/README.md). Plans for upcoming work are in `docs/` (`*_PLAN.md`), among them [docs/WIDESCREEN_HUD_PLAN.md](docs/WIDESCREEN_HUD_PLAN.md) (the native 16:9 HUD) and [docs/MEMORY_PLAN.md](docs/MEMORY_PLAN.md) (memory savings within the game's 2 GB).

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
