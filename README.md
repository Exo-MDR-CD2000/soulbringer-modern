# Soulbringer Modern

Fixes that make **Soulbringer** (Gremlin Interactive / Infogrames, 2000) play properly on modern Windows PCs and widescreen monitors. It's a mod, not a source port: it adds a small drop-in DLL to your own copy of the game and leaves the game's files untouched.

> **Status: 0.2.0 in development.** Latest build: 0.2.0-beta.1 (pre-release, on the Releases page); latest full release: 0.1.1 (widescreen world). In the 0.2.0 builds, menus are pillarboxed, the HUD has proper proportions with selectable layouts and reacts where it is drawn, and all text is enlarged and redrawn sharp, with sizes by category in a simplified settings file. Development targets 4K (3840×2160, 16:9). See the [roadmap](docs/ROADMAP.md) and [changelog](CHANGELOG.md).

## Features

| | Feature | Status |
|---|---|---|
| ✅ | **Native widescreen (Hor+)**: the world is drawn with correct proportions at any aspect ratio (16:9, 16:10, 21:9…). You see more on the sides instead of a stretched image. | 0.1.0 |
| ✅ | Mouse picking stays accurate in widescreen. | 0.1.0 |
| ✅ | Aspect-ratio cap (`MaxAspect`): on screens wider than the cap, the game is pillarboxed to the cap with the HUD at its edges. A safety net for ultrawide screens (not yet tested on a real ultrawide monitor). | 0.2.0-beta.1 |
| ✅ | Optional settings file, plus a developer log for reverse-engineering: automatic capture of every new screen, hover/tooltip and click events (including in-game DirectInput clicks), the game's text decoded back into words, F11 screenshots paired with a frame capture. | 0.1.0 – 0.2.0-beta.1 |
| ✅ | Full-screen menus (main menu, options, inventory, character…) at their native 4:3 shape, centered with black bars. | 0.2.0-beta.1 |
| ✅ | HUD layouts (`Hud`): **split** (bottom bar bottom-center, action column at the right edge), **right** (whole HUD in the bottom-right corner), **center**, or the original **stretched**. All correctly proportioned. | 0.2.0-beta.1 |
| ✅ | Larger mouse cursor (`CursorSize`). | 0.2.0-beta.1 |
| ✅ | Mouse hover and clicks on the moved HUD mapped correctly: the game is told the HUD button under the mouse at its original position, the cursor is drawn where the mouse is. Confirmed in game with `split` and `right`. | 0.2.0-beta.1 |
| ✅ | Readable text everywhere: the game lays out all its text at a larger size itself (lines wrap, boxes grow), with one size for all text and optional sizes by category (menus, screens, in-game) and by screen or area (main menu, options, conversations, HUD labels, messages…). | 0.2.0-beta.1 |
| ✅ | Every game font redrawn sharp in the game's own colours (`[Fonts] All=Sharp`): names, tooltips and journal from Soulbringer Text, menus and conversations from Soulbringer Uncial, interface text and combat numbers from Montserrat ExtraBold, credits from Soulbringer Credits. Per font: `Original`, an alternative (Cardo, MedievalSharp), or a font file of your own for names and menus. | 0.2.0-beta.1 |
| 🔜 | Conversation screen layout. | planned (0.2) |
| ✅ | **EAX 2.0 environmental audio** (reverb that changes with the place) through [DSOAL](https://github.com/kcat/dsoal), bundled: `install.bat` puts DSOAL's `dsound.dll` and `dsoal-aldrv.dll` in the game folder and the game turns its own EAX on (keep the launcher's EAX option off). A 10-second message after the start confirms it ("EAX 2.0 on (DSOAL)", `[Debug] EaxNotice`). | 0.2.0-dev |

Cutscenes keep their original 4:3 pillarboxed presentation.

## Requirements

- Soulbringer from **GOG** or **Steam**. Both stores ship the same build, which includes GOG's 2012 compatibility patch (`patch.dll`) and the modern resolution list.
- Most systems need **[DDrawCompat](https://github.com/narzoul/DDrawCompat)** to run the game (`ddraw.dll` in the game folder). It is bundled: `install.bat` puts DDrawCompat v0.7.2 in the game folder if there is no `ddraw.dll` there yet; a `ddraw.dll` you already have is kept. Soulbringer Modern runs alongside it.
- Pick your monitor's native resolution in the game launcher.

Supported game files (checked automatically; the patch is skipped if the code doesn't match):

| File | SHA-256 |
|---|---|
| `SoulbringeVCnoeax.exe` | `4816ee96b7077b5f4ad2f1bb43cc60a95d073bbf02aef7be09f241ae0cc5c304` |
| `SoulbringeVC.exe` | `57c2d217d51ae21d4f267a96b6d0d872a21081024a5fe8332383d4dd264c75e9` |
| `D3d7Lib.dll` (original renderer) | `a76cdfb79a4a238d117ab599f8b6834e187b19617986192ee660de2b4a87152b` |

### Frame rate

The game is reported to run too fast above 60 FPS. Soulbringer Modern doesn't limit the frame rate; use DDrawCompat's limiter instead. `install.bat` puts DDrawCompat's settings file, `DDrawCompat.ini`, in the game folder if there is none (DDrawCompat's own sample: every setting at its default, commented out). In it, uncomment and set:

```ini
FpsLimiter = flipend(60)
```

Check the DDrawCompat documentation for the exact syntax for your version.

## Install

1. Download the latest `SoulbringerModern-x.y.z.zip` from **Releases**.
2. Extract it into your Soulbringer folder, the one that contains `SoulbringeVC.exe`. For Steam that's usually `...\steamapps\common\Soulbringer`.
3. Run **`install.bat`**.
4. Start the game as usual.

The installer renames the game's renderer `D3d7Lib.dll` to `D3d7Lib_orig.dll` and puts the Soulbringer Modern `D3d7Lib.dll` in its place. It does this both in the game folder and in `data\Stealth\Render`.

If the game folder has no `ddraw.dll` yet, it also copies the bundled DDrawCompat there, and its settings file `DDrawCompat.ini` if there is none (`install.bat noddraw` leaves it out). For EAX it also copies DSOAL's `dsound.dll` and `dsoal-aldrv.dll` (bundled in `SoulbringerModern\dsoal\`) into the game folder. If the folder already has a `dsound.dll` that isn't Soulbringer Modern's, it is left alone. To install without EAX, run `install.bat noeax`. Nothing else is changed.

## Known issues

- **0.1.1 (release):** the UI, HUD and menus are still stretched horizontally.
- **0.2.0-beta.1:** the moved HUD reacts where it is drawn. On the world beside the centered bar or left of the column, clicks act slightly above the bar line or left of the column line (the game still has its HUD there; a possible fix is in the roadmap). If the cursor misbehaves over the HUD, `[Debug] HudMouse=0` turns the mapping off.
- **0.2.0-beta.1, text sizes:** some text has no setting of its own yet and follows its category's `All` (e.g. the quit dialog follows `[Text.Menus] All`, interface text not identified yet follows `[Text.Screens] All`). Fixed panels such as the options menu can cut off text that is too large. The character stats, Encumbrance and stack counts share one size (`[Text.Screens] Character`).
- `MaxAspect` hasn't been tested on a real ultrawide monitor yet.
- **0.2.0-beta.1, resolutions:** development targets 3840×2160 (16:9) and only that has been play-tested. The layout, HUD clicks and tooltips are computed from the screen size and checked offline at 16:9, 16:10 and 21:9; an in-game pass at 1080p, 1440p and 16:10 is planned for later. Aspect ratios wider than 16:10 (21:9, 32:9) are not a focus: they should work, or use `MaxAspect` to cap them.
- **Upgrade from 0.1.0:** 0.1.0 could crash on some PCs because the game loads its renderer twice. Install 0.1.1 or later. Just run the new `install.bat` over the old version.

### Checking that EAX works

- **On screen:** for 10 seconds after the game starts, the top of the screen says "EAX 2.0 on (DSOAL)" (`[Debug] EaxNotice=1`, the default). "DSOAL found, but EAX is off" means DSOAL is there but the game did not turn EAX on; without DSOAL nothing is shown.
- **Soulbringer Modern's log** (`[Debug] Log=1`): `eax: on, version 2.0; DirectSound: …\dsound.dll (DSOAL, …)` at the start and `eax: region N` whenever the reverb region changes.
- **DSOAL's own log**, to see every reverb setting the game sends: start the launcher from PowerShell with DSOAL's logging switched on. It must be level **4** (level 3 shows the EAX check but not the settings), and the file grows by tens of MB per minute, so keep the session short:

```powershell
$env:DSOAL_LOGLEVEL = '4'; $env:DSOAL_LOGFILE = "$PWD\dsoal.log"; .\Soulbringer.exe
```

  (run it in the game folder). Each region change shows `BufferProp::Set (…)->(DSPROPSETID_EAX20_ListenerProperties, …)` lines.

## Uninstall

Run **`uninstall.bat`** in the game folder. It restores the original `D3d7Lib.dll` files and removes DDrawCompat and DSOAL if `install.bat` put them there (files you had before are never removed).

## Settings

Edit `SoulbringerModern.ini` in the game folder. Every setting is explained in the file itself; this is its layout:

```ini
[Display]
Widescreen=1     ; 0 = original stretched image
MaxAspect=0      ; cap, e.g. 16:9 or 21:9: wider screens get black side bars

[Interface]
Layout=1         ; 0 = original stretched menus and HUD
Hud=split        ; split | right | center | stretched
CursorSize=200   ; cursor size in percent

[Text]           ; text sizes in percent (50-600); 0 = follow the level above
Size=200         ; all text
Tooltips=0

[Text.Menus]     ; All, MainMenu, SaveList, Options
[Text.Screens]   ; All, Character, Labels, Journal, Map, Credits
[Text.Game]      ; All, Conversations, HudLabels, Names, Messages, PlaceNames, CombatNumbers

[Fonts]
All=Sharp        ; every game font redrawn sharp | Original
Names=           ; per font, empty = follow All: Names, Tooltips, Journal, Menu, Interface, Numbers, Credits
                 ; (a name such as Cardo or MedievalSharp, Original, or for Names / Menu a .ttf file of your own)

[Debug]
Log=0            ; 1 = write SoulbringerModern_<exe>_<pid>.log (developers only)
AutoCapture=1    ; with Log=1: capture every new screen automatically (F9 forces one)
ScreenshotKey=F11 ; with Log=1: screenshot (Screenshots\ in the game folder) plus a frame capture; 0 = off
Stock=0          ; 1 = every enhancement off (the game as shipped), for reference screenshots
TextHook=1       ; troubleshooting: 0 = the game's own text layout (only cursor tooltips are stretched)
HudMouse=1       ; troubleshooting: 0 = HUD clicks as if the HUD were still stretched
HideSpaceQuads=1 ; troubleshooting: 0 = the game's own drawing of spaces in wrapped text (thin lines above the text)
EaxNotice=1      ; with DSOAL in the game folder: show for 10 s whether EAX is on ("EAX 2.0 on (DSOAL)")
ConversationPortraitHold=0 ; experimental: 1 = draw the last NPC portrait in the frames the game skips (the flicker at each line); needs more testing
FontPlaces=0     ; developers: 1 = "place:" lines in the log name the code behind every new text
```

An item follows its category's `All`, which follows `[Text] Size`. Text the game draws in a place that has no item yet follows its category.

**Upgrading from an earlier 0.2.0 development build:** the settings file changed on 2026-11-28 (`[UI]` and the `…TextScale` / `…Font` keys are no longer read). Replace your `SoulbringerModern.ini` with the shipped one and set your sizes again; `docs/DEVLOG.md` (2026-11-28) lists where each old setting went.

## How it works

Soulbringer doesn't talk to Direct3D directly. It loads a renderer plug-in, `D3d7Lib.dll`, and calls 76 named functions in it (see [docs/RENDERER_API.md](docs/RENDERER_API.md)). Soulbringer Modern is a proxy for that plug-in:

- **Pass-through.** Every renderer call is forwarded unchanged to the original DLL. Rendering itself is still done by the game's own renderer, and DDrawCompat underneath it.
- **In-memory patches.** When the game starts, the proxy patches the running game in memory, after checking that the original bytes are exactly what it expects. Nothing on disk is modified.
- **Widescreen.** The game computes its projection as *vertical scale = 0.8 × 4H/3W* but *horizontal scale = 0.8* (a constant), which stretches the picture horizontally on any non-4:3 screen. The patch gives the horizontal scale the same 4H/3W factor. The patch is removed again if the game unloads the renderer, so the game never calls into an unloaded DLL. The full analysis, with addresses, is in [docs/DEVLOG.md](docs/DEVLOG.md).
- **UI.** The game designs all 2D on a 640×480 canvas and stretches it to the screen (×6 horizontally but ×4.5 vertically at 4K). Drawing is deferred: vertices wait in the renderer's buffer until `RenderAllBuffers`/`EndFrame`, so the proxy can re-place them first. It tells UI from world by depth (`rhw`), recognises screens from what is drawn (a menu is the 6-tile full-screen background), and moves elements: menus centered at 4:3, HUD tiles anchored to their edges as rigid pieces, the cursor and tooltips left with the real mouse.
- **Debug log.** With `Log=1` the proxy also records what the game draws and does (screens, hover boxes, text, clicks) so the layout can be tested offline by replaying real sessions (`tests/`).

## Building from source

You need **LLVM** (clang, lld-link, llvm-dlltool) and **Python 3**. No Visual Studio or Windows SDK is required.

```sh
./build.sh        # Linux / macOS / Git Bash
build.cmd         # Windows command prompt
./make_release.sh # build + package dist/ into release/SoulbringerModern-<version>.zip
```

Output: `build/D3d7Lib.dll` (32-bit).

Run the regression tests with `python3 tests/replay/replay.py` (needs a C compiler; Pillow optional for pictures). See [tests/README.md](tests/README.md).

## Repository layout

```
src/soulbringer_modern.c   proxy DLL: forwarding, patches, debug logging
src/gen_stubs.py           generates the 76 export stubs + .def file
src/exports.txt            export names of the original D3d7Lib.dll (ordinal order)
src/imports/*.def          import definitions (no Windows SDK needed)
src/ui_layout.inc          UI layout rules (menus pillarboxed, HUD anchoring, aspect cap bars)
src/hover_log.inc          debug log: cursor, tooltips/labels, text, world under the cursor
src/dinput_mouse.inc       in-game DirectInput mouse: HUD mouse mapping, clicks for the log
src/screenshot.inc         debug: F11 screenshot paired with a frame capture
src/font_places.inc        per-place fonts: copies of a shared font per place ([Debug] FontPlaces)
src/eax_notice.inc         EAX check: the game's EAX state, log line, 10-second message from a texture of its own
src/text_decode.inc        debug log: drawn text decoded back into words (from the game's fonts)
src/font_probe.inc         debug log: font texture pages and surfaces (read only, HD fonts research)
src/font_pages.inc         HD fonts: larger font pages with redrawn glyphs (plain C, shared with tests/fonts/)
src/font_hd.inc            HD fonts in the game: larger A8R8G8B8 font textures, GDI redraw ([Fonts])
dist/fonts/                Cardo-Bold.ttf, Montserrat-ExtraBold.ttf, EagleLake-Regular.ttf (source of SoulbringerUncial-Regular.ttf), MedievalSharp-Regular.ttf, SoulbringerText-Regular.ttf + licences (SIL OFL), shipped for the font redraws
tools/ui_font_preview.py   interface font redraw: offline pages and previews (runs the DLL's drawing code)
dist/                      files shipped in the release zip (installer, ini)
third_party/ddrawcompat/   DDrawCompat v0.7.2 (32-bit ddraw.dll, unmodified, 0BSD) with its licence; see its README.md
third_party/dsoal/         DSOAL + OpenAL Soft (32-bit DLLs, unmodified, LGPL) with their licences; see its README.md
tests/                     replay regression test + recorded frame captures
tools/sbm_log.py           reads a debug log: events, before/after pictures
tools/font_surface.py      renders and checks the font surface dumps
tools/font_preview.py      HD fonts: builds font pages from a TrueType face and renders previews
docs/DEVLOG.md             reverse-engineering log: addresses, findings, tests
docs/RENDERER_API.md       the Stealth renderer plug-in interface
docs/ROADMAP.md            what's next
docs/TEXT_SCALING_PLAN.md  plan for readable text (step 3)
CLAUDE.md                  working notes for AI-assisted development (build, test, deploy rules)
.github/workflows/         GitHub Actions: build, tests, release zip, draft release on a version tag
release/                   built release zips (not committed; GitHub Actions attaches them to Releases)
```

## Versioning

[Semantic versioning](https://semver.org). The version is `SBM_VERSION` in `src/soulbringer_modern.c`; development builds carry a `-dev` suffix, test builds a pre-release suffix such as `-beta.1`. Every change is listed in [CHANGELOG.md](CHANGELOG.md) under the next version.

Builds are made by GitHub Actions ([`.github/workflows/build.yml`](.github/workflows/build.yml)): every push to `main` and every pull request is built and tested, and the zip is kept as a workflow artifact. To release, set `SBM_VERSION` and push the tag `v<SBM_VERSION>` (e.g. `v0.2.0-beta.1`): the workflow builds the zip and creates a **draft** release with it (a pre-release if the version has a suffix), ready to publish on GitHub. Its notes are `docs/release-notes/<SBM_VERSION>.md` (short: install, major changes, known issues; write it before tagging), always with a link to the full CHANGELOG; without that file the notes are just the install steps and the link.

## Legal

This project contains **no game code, art, or data**. It only works with a legally owned copy of Soulbringer. Soulbringer is © its respective rights holders. This project is not affiliated with or endorsed by them, GOG, or Valve.

## Credits

- Reverse-engineered and written by Claude (Anthropic), directed and play-tested by the repository owner.
- Inspired by [requiem-modern](https://github.com/xkaliva0/requiem-modern).
- [Cardo](https://scholarsfonts.net/cardofnt.html) by David J. Perry (SIL Open Font License), bundled for the redrawn fonts.
- [Montserrat](https://github.com/JulietaUla/Montserrat) by the Montserrat Project Authors (SIL Open Font License), ExtraBold instance bundled for the redrawn interface font.
- [Eagle Lake](https://fonts.google.com/specimen/Eagle+Lake) by Astigmatic (Brian J. Bonislawsky) and [MedievalSharp](https://fonts.google.com/specimen/MedievalSharp) by wmk69 (SIL Open Font License), bundled for the redrawn menu font; Eagle Lake as "Soulbringer Uncial", modified with lining figures (`tools/make_menu_font.py`).
- **Soulbringer Text** (`SoulbringerText-Regular.ttf`): an upscaled outline version of the game's text font (names, tooltips, journal), made for this project and released under the SIL Open Font License.
- [DDrawCompat](https://github.com/narzoul/DDrawCompat) by narzoul (BSD Zero Clause License), which keeps the game running on modern Windows; v0.7.2 bundled unmodified (`third_party/ddrawcompat/`).
- [DSOAL](https://github.com/kcat/dsoal) and [OpenAL Soft](https://github.com/kcat/openal-soft) by Chris Robinson (kcat) and contributors (GNU LGPL), bundled unmodified for EAX; licences, versions and source in `third_party/dsoal/` and on each release.
- GOG for the 2012 compatibility patch shipped with the game.
