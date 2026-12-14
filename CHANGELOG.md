# Changelog

Each version lists its changes by category: **New features**, **Fixes**, **Changes** (behaviour or settings that work differently), **Bundled software**, **Developer tools**, **Build and tests**, and **Known issues**. Setting names are those of the current `SoulbringerModern.ini`; the names used by 0.2.0 development builds before 2026-11-28 are mapped in [docs/DEVLOG.md](docs/DEVLOG.md) (2026-11-28, "settings file simplified").

## Next version (not released)

### New features
- `D3d7Lib.dll` writes `SoulbringerModern\devices.txt` after the renderer lists its devices (in GOG's launcher and at each game start): every DX7 device with its display modes in the renderer's own numbering, for the coming Soulbringer Modern launcher. Written only when it changes; safe to delete.
- **`[Display] Monitor`**: the monitor the game opens on (`DISPLAY2`, as Windows numbers them; empty = the main monitor), in every `[Display] Mode`. The display module creates the game's Direct3D 9 device on that monitor's adapter; in borderless and windowed the window and the mouse pointer stay on it and no monitor changes resolution; in exclusive fullscreen that is all it changes (a refresh rate the monitor lacks falls back to its default, a refusal to the main monitor). Needs the display module. Not yet tried in game.

### Developer tools
- The launcher `SoulbringerModern.exe` (`src/launcher/`, LAUNCHER_PLAN step E; built by `build.sh`, not in the zip yet): standard Windows window with the launcher banner, monitor, resolution (from `devices.txt`) and display mode, checks of the install, and Play writing `SoulbringerModern.ini`, `LauncherConfig.ini` (as GOG's `patch.dll` does) and `data\devopt.ini` before starting the game. The monitor choice is carried out by the display module (`[Display] Monitor`); changing the monitor selects that monitor's native size (the last start's size only when the launcher opens).

### Build and tests
- `tests/launcher/test_launcher_core.c` (ini editing, `LauncherConfig.ini` text, `devices.txt`) and the Windows smoke test `tests/launcher/smoke.sh` (scratch game folder and `APPDATA`; the launcher's imports must equal `tests/launcher/imports.txt`).

## 0.2.7 (2026-12-11)

### New features
- **In-game settings menu** (experimental): `[Interface] MenuKey` (default F10) opens a panel over the game, styled like the game, with pages in a tab strip (Q/E, PageUp/PageDown or Ctrl+Tab change page): Graphics (`[Display] Mode`, and DXWrapper's anti-aliasing, anisotropic filtering, v-sync and FPS counter, written to `dxwrapper.ini` in the game folder and applied at the next start; with no `dxwrapper.ini` there they are shown dimmed as "not installed" and change nothing), Interface (`Layout`, `Hud`, `MaxAspect`, `CursorSize`, `DragScrollBar`, `DragGrabMargin`, `MenuKey`), Text (the `[Text]` sizes), Font fixes (the `[FontFixes]` switches), Fixes (the `[Fixes]` switches), Textures (`[Textures]` `Interface`, `World`, `MaxSize`, `Compress`, `CacheMB`, `DiskCache`, `ReserveMB`; all apply at the next start) and Sound (`[Sound] EaxNotice`, seconds, next start) and About (the version, a short explanation of the mod and the credits; select a row for its details), under headings; sliders, Off/On switches and choices (◀ value ▶); a setting that only applies when the game starts again is saved at once and tagged "next start": the quit box's brass frame and the options screen's sliders (read from the player's own `data\qu.b16` and `data\optblu.b16`; no game art ships), Soulbringer Uncial and Soulbringer Text. Up/Down select, Left/Right change (a slider by its step, Shift: 1; a switch Off/On; a choice to the previous/next option), Enter toggles a switch or picks a choice's next option, Delete makes a size follow its category again, Backspace undoes every change since the menu opened (on every page), Escape or the key again closes it. The mouse works too: the game's cursor is drawn over the panel; pointing at a row highlights it, a click picks a tab (or an end arrow), a choice's arrow or a switch's half, closes the menu with its button (shown pressed, in orange, while held; closes when let go on it); the pointer is the cursor's own point (the arrow's tip in the game, the pentagram's centre in the main menu), and a slider's knob is dragged (snapped to its step, applied when the pointer rests and on release; a slider moved by key or mouse shows its value at once and is saved and applied once it rests for 0.2 s or is let go, so the menu stays smooth); a click outside the panel does nothing, and the game gets no clicks or wheel while the menu is open (nor the click that closed it); in gameplay the game's cursor rests on an empty spot of the HUD bar while the menu is open, so it no longer turns into the interact cursor over objects behind the panel. The panel is 88 % of the screen tall on every page, with a title bar ("Soulbringer Modern settings" and a close button) and the frame's rails matching on both sides of the centre ornament. An info area at the bottom shows the selected setting's name, its tags (`default: ...`, `changed`, `experimental`, `next start`), its description (read from the comments above its key in the player's `SoulbringerModern.ini`; for a choice, the line of the chosen value) and the keys that work on it. Each change is saved to `SoulbringerModern.ini` at once and applied live; while the menu is open the game gets no keys or mouse buttons (it keeps running). Drawn from the EAX message's texture (no new texture); off under `[Debug] Stock=1` (`src/settings_menu.inc`, `docs/LAUNCHER_PLAN.md` 12.5).
- **Settings menu smoother**: changing a slider or switch no longer redraws the info area (only its tags change), the info area follows the mouse pointer once it rests on a row for 0.1 s (keys and clicks at once), and a redraw is sent to the graphics card in the next frame, so a change no longer drops a frame.
- **Live settings** (experimental): while the game runs, `SoulbringerModern.ini` is checked once a second, and the settings the mod applies every frame change at once when the file is saved: `[Display] MaxAspect`, `[Interface] Hud`, `CursorSize`, `DragScrollBar`, `DragGrabMargin`, `[FontFixes] HideSpaceQuads`, `WideTextLines`, `DescriptionSpacing`, the `[Fixes]` switches except `PathfindingFix`, `[Debug] HudMouse`. A setting whose feature was off at start, and all other settings (text sizes, fonts, textures, display), still apply at the next start; with `Log=1` each change is logged (`settings:` lines). Nothing is live under `[Debug] Stock=1`. The first step towards the in-game settings menu and the Soulbringer Modern launcher (`src/live_settings.inc`, `docs/LAUNCHER_PLAN.md` section 12).
- **Live text sizes** (experimental): the `[Text]` sizes change while the game runs too: the fonts the game holds are scaled again at once (`tx_live`, `tx_unscale_font`). Text already laid out (an open journal page or description) keeps its line breaks until the game lays it out again. Needs a size other than 100 at start (otherwise the text hook is not in); an item's own size needs the font copies that are made at start when an item differs from its category. Sizes above 400 are drawn from the 4x font pages (less sharp) until the next start.
- **Mouse speed** (`[Interface] MouseSpeed`, 10-800 %, default 100 = the game's own): the game moves its cursor one pixel per mouse count, so it crawls on large screens; 200 moves it twice as far (suggested at 4K). `MouseSpeedFollowsScreen=1` also scales it with the screen height (x2 at 4K, x1 at 1080p). Slow movements stay smooth (no lost counts at low speeds, no jumps at high ones); turning the camera with the right button keeps the game's speed. Both change live and are on the settings menu's Interface page; off under `[Debug] Stock=1`. With `Log=1`, `mouse:` lines check how the game copes with fast-polling mice (reads, events, DirectInput overflows, the longest gap between reads)); tested with an 8000 Hz mouse: the game reads only whole movement totals, so nothing is lost and no fix was needed.
- **Camera speed** (`[Interface] CameraSpeed`, 10-800 %, default 100 = the game's own): how fast the camera turns while the right button is held, separate from the mouse speed and not tied to the screen size; live, on the settings menu's Interface page, off under `[Debug] Stock=1`.

### Changes
- **EAX message restyled** like the settings menu's title bar: a dark band with the quit box's glow and thin gold rules, soft ends, "EAX 2.0 on" (or "EAX off") in Soulbringer Uncial with an orange "DSOAL" tag beside it, the band only as wide as the message; still centred at the top for `[Sound] EaxNotice` seconds, fading out. The glow is read from the player's own `data\qu.b16` (a plain brown band without it).
- `[Text] Character` now also sizes the character screen's gold, armour value and advancement points (menu-font numbers that followed `[Text] Menus`).

### Build and tests
- Replay test "settings menu" (`tests/menu/test_settings_menu.c`).
- Replay test "live settings" (`tests/live/test_live_settings.c`); the text hook test now changes every font's size live and compares it with the font loaded fresh at that size (harness `LV`).
- Replay tests "mouse speed" (`tests/mouse/test_mouse_speed.c`, also `CameraSpeed`) and "eax notice" (the restyled banner, `tests/eax/test_eax_notice.c`).

## 0.2.6 (2026-12-09)

### Changes
- **`[Sound] EaxNotice` is now a number of seconds** (1-60, default 5; `0` = never): how long the "EAX 2.0 on (DSOAL)" message stays after the start. Before it was on/off and always 10 seconds. An ini from an earlier version with `EaxNotice=1` now shows it for 1 second: set the seconds you want.

## 0.2.5 (2026-12-08)

### New features
- `[FontFixes] DescriptionSpacing` (experimental, on; off with `Stock`): on screens wider than 4:3 the item description box no longer crowds its letters together. Its lines are wrapped at the width the box has on screen and moved as a whole by the box's left edge, so the game's letter and word spacing is kept; long descriptions get a few more lines to scroll; checked at 4K and 1080p (`src/text_box.inc`, `src/text_box_hook.inc`, `docs/DESCRIPTION_SPACING_PLAN.md`).
- `[Interface] DragScrollBar` (experimental, on; off with `Stock`): the item description's scroll bar can be held and dragged; the thumb follows the mouse and the text follows a line at a time. The game itself only moved it one line per click (`src/scroll_drag.inc`, DESCRIPTION_SPACING_PLAN section 7). `[Interface] DragGrabMargin` (default 8 px at 1080p, scaled with the height): how far above or below the thumb a press still grabs it.

### Fixes
- **`[Interface] Hud=extended` by default** (the native 16:9 HUD; screens narrower than 16:9 get `right`): the mod is preconfigured for 16:9 screens. `split` was the old default; players with an ini from an earlier version keep their own value.
- **`[Fixes] PathfindingFix` on by default** (experimental; off with `Stock`): the game's own pathfinding instead of the GOG/Steam `patch.dll` change, so the ferryman Allis walks down the road with you at the start. `0` = as released (the old default). Players with an ini from an earlier version keep their own value.
- **Scroll thumb no longer hidden by a black box** (`[Fixes] ScrollThumbOnTop`, experimental, on; off with `Stock`): an oversight of the original game. The item description's thumb is cut out of the inventory background (`data\exatru.b16`), and the game covers the painted original with a black box, but draws that box over the moving thumb too, so the thumb vanished one line down. The box is now drawn under the thumb, and half a texel taller, so the painted thumb's orange bottom edge no longer shows below it (`src/thumb_cover.inc`).

### Developer tools
- `sprite trace:` log lines (`Log=1`): the description's scroll thumb and the black box: their sprite records and the exe code that draws them.
- `text box:` log lines (`Log=1`): the scrolling box that draws item descriptions: its rectangle, the width its lines were wrapped for, font, scroll position, glyphs and lines drawn, the drawn width (`src/text_box_log.inc`; first step of the item description spacing fix, `docs/DESCRIPTION_SPACING_PLAN.md`). Also `scroll bar:` lines: the description box's scroll thumb, scroll position, cursor and mouse buttons, for the planned scroll-bar dragging.

## 0.2.4 (2026-12-07)

### Fixes
- **`install.bat` and `uninstall.bat` work in folders with brackets in their path**: in the GOG and Steam default folders under `C:\Program Files (x86)\...` the installer stopped at once with a script error (`\GOG was unexpected at this time.`), and a double-clicked window closed before anything showed, so it looked as if nothing happened. Nothing was installed. Both scripts now run in any folder (also with `&`, `!`, `%` or spaces in its path, or a network path). When the game folder needs administrator rights to change (under Program Files), they now ask Windows for them and continue in a new window, instead of failing on every file; if the rights are not given they say so and wait for a key. A wrong folder also tells you not to start `install.bat` from inside the zip.
- **Long item descriptions drawn whole** (`[Fixes] LongText=1`, experimental, on by default; checked in game at 4K): at 4K with smaller text sizes, long descriptions (the letter from Andrus) ran past their box at the game's position, with dots and commas away from their words and a second copy of the title in the middle of the screen. The game's renderer holds 2000 vertices of one font page per draw pass; when a description needs more, it draws the full buffer at once and starts it again, before Soulbringer Modern has placed the text. The layout is now applied just before that happens, and nothing is moved twice. Costs no extra memory (the renderer's buffers are not enlarged). `0` = as before.

### Developer tools
- `text buffer:` log lines (`Log=1`): the vertex buffer size the game asks the renderer for, each new peak of 1200+ vertices of one material in one draw pass and every pass over the size, buffers the renderer started again, its own vertex buffer count, and a summary at the end (`src/text_buffer_log.inc`).

### Known issues
- *(found after the release, 2026-12-07)* **Windows 11 Smart App Control** blocks DLLs without a publisher signature: "Part of this app has been blocked ... we can't confirm who published `D3d7Lib_orig.dll`" (and `patch.dll`). It blocks the game's own files (GOG's `patch.dll`, the game's original renderer), not only this mod's. Turning it off fixes it (confirmed by a Windows 11 player: 0.2.4 installs and runs); README "Troubleshooting" and the zip's `README.txt` say how, from the next version.

## 0.2.3 (2026-12-07)

### Fixes
- **Sharp compass and quit/load box, optional** (`[Fixes] HudCompass`, `[Fixes] DialogBoxes`, experimental, **off by default**: the rest of the menus stay smooth, so the original look is kept; set to 1 to try them): the game draws the compass at the bottom left and the "Quit the game?" / "Load this game?" box smoothed, so at high resolutions they look blurry next to the sharp HUD and menus. With the settings on both are drawn sharp; the box also shows its last row and column of pixels, which the game left out. The compass stays smooth during its short grow animation; the box stays as the game draws it when opened from the in-game options (the options screen's own pieces are drawn together with it and would cover it).

- **Load dialog text as large as the quit dialog's**: "Load this game?", Yes and No followed `[Text] Menus` instead of `[Text] MainMenu`, so they were smaller than the quit dialog's text; they now follow `MainMenu` too.

- **Options text no longer small after cancelling a load**: after No in the load dialog, Music, Sound FX, Speech, their values and Load / Save / Quit were drawn at the `[Text] Menus` size instead of `Options` (two more places where the game resets its shared text pool).

- **Letter spacing of one-line text** (`[FontFixes] WideTextLines=1`, experimental, on by default): on screens wider than 4:3 the layout moved each letter of menu and HUD text by its own centre, so letters and words crowded together (a third closer at 16:9) and could overlap ("Bash" in the HUD column). Labels, buttons and other one-line text are now moved as a whole, with the game's letter spacing, anchored at the centre of the game's text box (or, for lists such as the save names, at the edge they share). Wrapped text (item descriptions, the journal) is unchanged for now. `0` = letter by letter, as before ([docs/TEXT_SPACING_PLAN.md](docs/TEXT_SPACING_PLAN.md)).

- **Copyright sign as tall as the capitals** in the menu font (Soulbringer Uncial): Eagle Lake draws © as a small raised sign, so the main menu's copyright line showed a tiny ©; the game's own menu font draws it as tall as "C". `tools/make_menu_font.py` now scales it evenly to capital height on the baseline; no other glyph changed.

- **No gaps around f and j in the menu font** (`[FontFixes] MenuSpacing=1`, experimental, on by default): letters of Soulbringer Uncial that reach past their own space (f, j, R, h, r, x) were given extra room, so words like "Infogrames" had a gap on both sides of the f; menus, the save list, the quit dialog and conversations. They now overlap their neighbours as the font intends (the f's hook over the next letter, the j's tail under the one before) and each letter keeps its own spacing; where the overlap would make two letters touch (the f's hook and the dot of an i, "fl", "fh"), that pair keeps just enough room. `0` = with the extra room, as before.

- **Even letter gaps in the text font** (`[FontFixes] NamesTooltipsSpacing=1`, experimental, on by default; needs a text size other than 100): tooltips, place names on the loading screen, names under the cursor and messages (Soulbringer Text) had uneven gaps: some letters touching ("Nort", "ck" in "North Forest Shack"), others a few pixels apart, because each letter's width was rounded to the game's pixel grid (up to 1.75 px off at 350 %) and the face sets its letters very close. Each pair of letters is now placed by what is drawn, 4 page pixels apart, so their outlines meet without merging (about 3.5 px at 350 % on a 4K screen) and never more than one texel from the face's own spacing, exact to the screen pixel at every text size. `0` = as before.

- **Tooltips on the inventory and character screens as large as in the game**: they were drawn at the size of `[Text] Screens` (or `Labels`) instead of `[Text] Tooltips`, so with `Tooltips=300` and the screens at 250 "Back", "Compass", "Ring", "Hit Points" and the other tooltips there were smaller than in gameplay. The game draws them from three places of its own, which were taken for character and equipment labels; they now follow `Tooltips` like every other tooltip.

- **One baseline for every letter** (`[FontFixes] EvenLetterHeights=1`, experimental, on by default; needs a text size other than 100): at sizes that are not a whole multiple (250 %), letters whose box in the game's font is a row taller (C, E, B in "CUT" and "ENCUMBRANCE") came out a pixel taller and off the line; each letter is now drawn at its exact scaled height on the line's baseline.

- **Even letter gaps in the interface font** (`[FontFixes] InterfaceSpacing=1`, experimental, on by default; needs a text size other than 100): the redrawn interface font (Montserrat ExtraBold: stats, options, inventory numbers, HUD move labels) kept the old pixel font's spacing, so a 0 left a wide gap after it ("100/100", "84/100", "33/200") and the lilac HUD move labels sat looser than the yellow ones. Each letter is now spaced by what is drawn: its box narrowed where the old one was too wide, letter pairs kerned, and all three interface fonts use the yellow font's spacing. `0` = as before.

### Developer tools
- `text font spacing:` log lines (`Log=1`): per text font, the letter pairs spaced by their ink and, per text size, the pairs kerned; `tools/text_spacing_mockup.py` renders the three spacing options that were compared ([docs/TEXT_FONT_SPACING.md](docs/TEXT_FONT_SPACING.md)).
- `text spacing:` log lines (`Log=1`): for each text block on menu screens and the HUD, its text box, alignment, where its letters would be drawn letter by letter and as one line, and whether `WideTextLines` moved it ([docs/TEXT_SPACING_PLAN.md](docs/TEXT_SPACING_PLAN.md)).

### Changes
- **Font fixes in their own section**: the five text fixes moved from `[Fixes]` to a new `[FontFixes]` section right after `[Fonts]`, sorted by the font they change (all fonts: `WideTextLines`, `EvenLetterHeights`; Menu font: `MenuSpacing`, and `MenuQTail`, moved there from `[Fonts]`: a `MenuQTail=0` left under `[Fonts]` in an older ini is no longer read, so set it again under `[FontFixes]`; Interface font: `InterfaceSpacing`; Names and Tooltips fonts: `NamesTooltipsSpacing`), with names that say what they do. None of these was in a release, so no ini needs converting.
- **Player settings moved out of `[Debug]`**: `EaxNotice` to a new `[Sound]` section; the HD textures' `TexturePackDir` and `TextureReserveMB` to `[Textures]` as `PackDir` and `ReserveMB`. Old keys are not read: if you had changed one of these, set it again in its new place. `PathfindingFix` is no longer read from `[Debug]` either (its place since 0.2.1 is `[Fixes]`). `HideSpaceQuads` (the thin lines above wrapped text) moved from `[Fixes]` to `[FontFixes]` (all fonts): a `HideSpaceQuads=0` left under `[Fixes]` or `[Debug]` is no longer read, so set it again under `[FontFixes]`.
- **Clearer descriptions of `[Debug] TextHook` and `HudMouse`** in the ini and SETTINGS.txt: they are troubleshooting switches to keep at 1, what they make work, and what goes wrong at 0.
- **`[Text] Labels` removed**: everything it sized were the menu screens' tooltips, which now follow `[Text] Tooltips`. A `Labels=` line left in an older ini is ignored.
- **Shorter setting descriptions** in `SoulbringerModern.ini`: the experimental `[Fixes]` share one note (1 = on, 0 = as the game draws it) and two lines each; the long explanations stay in `SETTINGS.txt`.

## 0.2.2 (2026-12-06)

### Fixes
- **Sharp orb tops** (`[Fixes] HudOrbTops=1`, experimental, on by default, every HUD layout): the arcs on top of the two big orbs looked blurry next to the rest of the bottom bar, because the game draws them as sprites, which it smooths, and the bar as tiles, which it does not. They are now drawn together with the bar, unsmoothed, and with all 61 x 15 of their texels (the game stretched 60 x 14 over that space, so one column and one row came out twice). With `[Interface] Hud=extended` they come from the extended HUD's own art. `0` = as the game draws them.
- **HUD pieces line up** (`[Fixes] HudTexels=1`, experimental, on by default, every HUD layout): the game left out the last row and column of every HUD piece's art (the action column 123 x 191 of its 124 x 192, each bottom-bar tile 255 x 63 of 256 x 64, the selector) and stretched the rest, so the column and the bar were up to half a pixel of the art (about 2 px at 4K) apart where they meet. Every HUD piece now shows all of its texels, 1:1 with the others. `0` = as the game draws them.
- **Sharp orbs on the inventory and character screens** (`[Fixes] MenuHudOrbs=1`, experimental, on by default): there the bottom bar is part of the screen's background, and the game draws the inventory, centre and portrait orbs over it as smoothed sprites, blurry next to the sharp bar (and one texel short, like the HUD pieces). They are now drawn together with the background, unsmoothed, with all of their texels, also while the mouse button is held on one (its pressed picture). The compass needle stays as the game draws it. `0` = as the game draws them.

## 0.2.1 (2026-12-06)

The first release since 0.1.1 without a test-build suffix (versions are plain numbers from now on: no `-beta`). It contains everything of the 0.2.0 test builds, listed here. Items marked *(0.2.1)* are new since 0.2.0-beta.5.

0.2.0 test builds: **0.2.0-beta.1** (2026-11-28), **0.2.0-beta.2** (2026-12-01), **0.2.0-beta.4** (2026-12-02: DXWrapper instead of DDrawCompat, HD textures) and **0.2.0-beta.5** (2026-12-05: borderless and windowed display modes without resolution switches, a `[Fixes]` section, the settings reference) on the Releases page; **0.2.0-beta.3** (2026-12-01, HD textures, built from the `texture-work` branch) was a zip outside the Releases page. Items marked *(beta.2)* are new in beta.2, *(beta.3)* new in beta.3, *(beta.4)* new in beta.4, *(beta.5)* new in beta.5; everything else was already in beta.1.

### New features
- **Native 16:9 HUD** *(0.2.1, experimental)* (`[Interface] Hud=extended`, 16:9 or wider; narrower screens get `right`): the bottom bar spans the whole screen, with compass and inventory at the far left, equal player and enemy gauges and the centre orb centred. The bar's art ships in `SoulbringerModern\hud` (three `.b16` pages made from the game's original HUD textures, retouchable); if those files are missing, the bar is rebuilt from the game's own `tpage74`/`tpage77`, and if that is not possible either, the HUD is `right`.
- *(0.2.1)* **Text and cursor at the game's own size by default** (`[Text] Size=100` and `[Interface] CursorSize=100`, were 200; also when the keys are missing): the shipped settings no longer assume a 4K screen. Raise them for your screen (suggested: 4K 200, 1440p 150, 1080p 100-125); the redrawn sharp fonts stay on.
- *(0.2.1)* **Options menu labels no longer lose their last letter** at larger text sizes ("Bloo", "Qui"): the game measured each word a pixel or two short at enlarged sizes and then left out the letter that stuck out. Words are now measured to their last letter's edge, which applies to all enlarged text.
- *(0.2.1)* **Options menu text all one size**: the values, Always Run and the sliders follow `[Text] Options` like the rest of the menu (they come from a shared pool of text objects that no setting covered, so they followed `Size`). This also holds when the options menu is opened a second time and after the quit dialog's No (the game hands the pool's text over from the screen that used it last).
- *(0.2.1)* **The quit dialog follows `[Text] MainMenu`** ("Quit the game?", Yes, No; from the main menu and from the in-game options); it followed `[Text] Menus`. Its box keeps the game's size.
- *(0.2.1)* **No gap after the menu font's Q** (`[Fonts] MenuQTail=1`, the default): the letter after "Q" starts under its long tail, so "Quit" no longer reads "Q uit"; 0 keeps the old spacing.
- **Settings reference** *(beta.5)* (`SETTINGS.txt` in the zip): every setting of `SoulbringerModern.ini`, the ones set in `dxwrapper.ini` and the launcher's, with defaults and recommendations, and what to try when something looks wrong.
- **Display modes** *(beta.5)*: `[Display] Mode` = `borderless` (the default: a frameless window over the monitor), `windowed` (a window with a title bar, its size remembered) or `exclusive` (DXWrapper's classic fullscreen). In borderless and windowed the screen no longer changes resolution: the intro videos play 4:3 with black bars, and a launcher resolution below the monitor's is scaled up. A new module, `sbm_display.asi`, does this; `install.bat` puts it in `scripts\` and DXWrapper loads it (`LoadPlugins = 1`, also set in a `dxwrapper.ini` an earlier install.bat put there).

**HD textures** *(beta.3, in testing)*
- **Replacement textures four times the game's size** from an HD texture pack whose `hd\` and `hd_b16\` folders are copied into the `HDTextures` folder in the game folder (the pack's own layout: the format of the [HD Textures](https://www.nexusmods.com/soulbringer/mods/2) pack by HelloKittyDeathMachine on Nexus Mods, which is not included). `[Textures] Interface` (menus, HUD, item pictures) and `World` (everything else) switch them separately; `CacheMB` sets the memory for HD files. `Compress=1` (on by default since 2026-12-03, experimental and off in beta.3) keeps HD textures compressed (DXT1): less memory and much shorter loading pauses, with almost no visible difference.
- Memory stays fixed during play: the HD files share one pool allocated at the start, only as many textures are enlarged as leave a reserve of free memory, and any problem falls back to the game's own texture. The HD fonts are not touched.

**Screen layout**
- **Menus at their original 4:3 shape**: main menu, options, inventory, character, journal and the other full-screen screens are centred with black bars instead of stretched.
- **HUD with correct proportions** in a choice of layouts (`[Interface] Hud`): `split` (default: bottom bar centred, action column at the right edge), `right` (whole HUD in the bottom-right corner), `center`, or the original `stretched`.
- **HUD clicks and tooltips follow the moved HUD**: the game is given the button under the mouse at its original position, and the cursor and its tooltip are drawn at the real mouse. Works with every HUD layout and aspect cap.
- **Aspect-ratio cap** (`[Display] MaxAspect`, e.g. `16:9`, `21:9`): screens wider than the cap are pillarboxed to it, with the HUD at the cap's edges.
- **Larger mouse cursor** (`[Interface] CursorSize`; default 200 % until 2026-12-05, now 100 %, the game's own size).
- **Conversation screen**: the NPC's portrait is square again (it was stretched to the screen width) at the top right, with the dialogue box beside it. When the player character speaks, their portrait is square at the top left *(beta.2)*.
- **Street talk** (guards and passers-by, no letterbox): the portrait is square, centred where it sits in the 4:3 picture, and the speech box moves with it.
- **Quest message centred**: "A new quest has been added to your journal." is centred over the HUD bar like the other messages.

**Readable text**
- **All text enlarged by the game itself**: fonts are enlarged when the game loads them, so lines wrap, boxes grow and line spacing follows the larger text (`[Text] Size`; default 200 % until 2026-12-05, now 100 %, the game's own size).
- **Text sizes by category and screen**, all in `[Text]`: `Menus` (main menu, save list, options), `Screens` (character, labels, journal, map, credits), `Game` (conversations, HUD labels, names, messages, place names, combat numbers), plus `Tooltips`. Each item follows its category, which follows `Size`; 0 = follow the level above.
- **Every game font redrawn sharp** in the game's own colours (`[Fonts] All=Sharp`), from bundled fonts:

  | Text | Font |
  |---|---|
  | names, messages, tooltips, place names, HUD bar labels, journal | Soulbringer Text (an upscaled version of the game's own text font) |
  | main menu, save list, quit dialog, conversations | Soulbringer Uncial (Eagle Lake with lining figures); MedievalSharp as an alternative |
  | options, stats, inventory numbers, HUD move labels, item descriptions | Montserrat ExtraBold |
  | combat damage numbers | Montserrat ExtraBold |
  | credits, GAME OVER | Soulbringer Credits (an upscale of the game's credits letters) |

  Each font can be set on its own in `[Fonts]`: `Original` (the game's letters), an alternative (`Cardo` for tooltips and journal, `MedievalSharp` for menus), or for names and menus a `.ttf`/`.otf` file of your own.
- **Natural letter widths** for the journal, tooltip, name and menu fonts: each letter gets its own cell on the font texture instead of being squeezed into the original pixel letter's box.

**Audio**
- **EAX 2.0 environmental audio** (reverb that changes with the place) *(beta.2)*: with DSOAL in the game folder (bundled, see below) the game turns its own EAX on; no game patch is involved. Keep the launcher's EAX option off. Confirmed with DSOAL's own log: each region's reverb settings reach OpenAL Soft and are applied.
- **EAX check on screen** *(beta.2)*: for 10 seconds after the start, "EAX 2.0 on (DSOAL)" at the top of the screen (in Soulbringer Credits), or "DSOAL found, but EAX is off"; nothing without DSOAL (`[Debug] EaxNotice`). With `Log=1` the log names the EAX state, the DirectSound in use and every reverb region change.

**Installer**
- **DXWrapper replaces DDrawCompat** as the bundled wrapper *(beta.4)*: `install.bat` installs DXWrapper (`ddraw.dll`, `dxwrapper.dll`) with settings for Soulbringer (`dxwrapper.ini`: one CPU core, v-sync, borderless fullscreen, 60 FPS limit) where the game folder has no `ddraw.dll`, and replaces a DDrawCompat that an earlier `install.bat` put there. In the user's play test the `ai.dll` crash no longer happened where it came early under DDrawCompat.
- `install.bat` also installs the bundled wrapper and DSOAL where the game folder has none *(beta.2)*; `install.bat noddraw` / `noeax` leave them out. `uninstall.bat` removes only what `install.bat` put there.

### Fixes
- **The mouse stays inside the game window with several monitors** *(beta.5)* (2026-12-04): DXWrapper's `EnableCursorClip = 1` is now on in the bundled `dxwrapper.ini`. Before, the hidden Windows cursor moved onto the other monitors while the game's cursor stopped at the edge, and things there lit up under it. `install.bat` does not replace a `dxwrapper.ini` the player already has: set it there by hand.
- **Allis's path at the start, experimental** *(beta.5)* (2026-12-03, `[Fixes] PathfindingFix=1`, off by default; in `[Debug]` until 2026-12-05, still read there): the GOG/Steam version's `patch.dll` changes the game's pathfinding (a guess about memory addresses decides whether a path point is valid), which is why the ferryman Allis walks around his hut instead of down the road with you. The setting puts `ai.dll`'s own code back at GOG's six hook points when the game starts (the same as `SkipAiFix=2` in GOG's `Config.ini`, without editing it); GOG's crash catcher is left alone. Tested once with DXWrapper: the right path and no crash through Madrigal. Under DDrawCompat the same change made an `ai.dll` crash come sooner. UCyborg's DirectX compatibility patch gets the right path the same way: its retail exe never loads `patch.dll`.
- **Crashes in `ai.dll`** (at the Guard Captain's conversation and in the area after his quest) *(beta.4)*: caused by DDrawCompat, the wrapper bundled in beta.2 and beta.3. The bundled DXWrapper replaces it, and the crashes did not happen with it.
- **`[Debug] Stock=1` now really turns everything off** *(beta.3)*: the EAX message, the experimental conversation-portrait switch and a texture test switch were not covered; a test now checks that every setting is either switched off by Stock or changes nothing on screen.
- **Thin white lines above and below wrapped text** (item and map descriptions) are gone *(beta.2)*: the game draws each space as a 1-pixel line (in the original game too, half as wide). `[Debug] HideSpaceQuads=0` shows them again. Report: [docs/TEXT_SPACE_LINES.md](docs/TEXT_SPACE_LINES.md).
- **The player's own conversation portrait** was still stretched (seen in the opening cutscene) *(beta.2)*.
- **Inventory items and the HUD weapon icon** were drawn a third too big on widescreen screens and covered their stack counts; they now have their original size.
- **Short labels no longer break onto two lines** when enlarged ("TOOL / TIPS", "SOUND / FX", "HIT / POINTS", "CUT / LOW").
- **Main menu and save list with enlarged text**: the copyright line stays at the bottom right; the save list shows the whole date and time instead of cutting it with "...".
- **Menu and conversation letters** no longer look letter-spaced ("r e f r e s h m e n t"): they keep their real width.
- **Tooltips**:
  - inventory item tooltips are enlarged and stay over their item;
  - tooltip boxes never cover the enlarged cursor;
  - a tooltip and its text move together;
  - labels under a tooltip (e.g. the COMBO slot label) stay put;
  - names under the cursor stay inside their box;
  - tooltips near a menu's edge stay inside the menu;
  - no small tooltip flashing at the HUD's old position while the mouse moves.
- **No ghost HUD in the world**: where the world now shows through the old stretched HUD area (beside the bar, left of the column), the game no longer finds its HUD there (no second "Compass" tooltip).
- **Installer: DSOAL could stop the game from starting** on a PC without the 32-bit Visual C++ 2015-2022 runtime (the game links DirectSound directly) *(beta.2)*. `install.bat` now checks for the runtime (`SysWOW64` on 64-bit Windows, `System32` on 32-bit), installs DSOAL only if it is there, otherwise shows an error with Microsoft's download link; a DSOAL it installed earlier is removed then. The runtime is not shipped with the mod.
- **Installer**: a `ddraw.dll` or `dsound.dll` that was already in the game folder is always kept as yours, also when it is identical to the bundled one, and never removed by `uninstall.bat` *(beta.2)*.

### Changes
- *(0.2.1)* **Text sizes in one `[Text]` section** (2026-12-06): `[Text.Menus]`, `[Text.Screens]` and `[Text.Game]` are gone; their `All` keys are now `[Text] Menus`, `Screens` and `Game`, the other keys keep their names. The section folds as one block in an editor. Copy your sizes over when updating from an earlier 0.2.0 build.
- *(beta.5)* New `[Fixes]` section of `SoulbringerModern.ini` (fixes for bugs in the game itself): `PathfindingFix` (still experimental: not yet tested through a whole playthrough) and `HideSpaceQuads` (tested, on by default) moved there from `[Debug]`. The `[Debug]` names in an older settings file are still read.
- **Logs in their own folder** *(beta.5)* (2026-12-03): with `[Debug] Log=1` each session's log goes to `SoulbringerModern\logs\`, named by the session's start date and time (`<date>_<time>_<exe>_<pid>.log`) instead of `SoulbringerModern_<exe>_<pid>.log` in the game folder. Frame captures (every draw call of a frame, ~95% of a log's size) are now a separate switch, `[Debug] FrameCapture=1` (off by default): a log without them is under 1 MB instead of ~10 MB. `AutoCapture`, F9 and the screenshot key's capture work only with it; F11 screenshots are saved either way. The font texture dumps (`SBM_fontpage_*.raw`, `SBM_fontsurf_*.raw`, `SBM_palette.raw`, ~21 MB, written to the game folder every session with `Log=1`) now go to `SoulbringerModern\font_dump\` and only with `[Debug] FontDump=1` (off by default).
- **PC specs in the log, no personal information** *(beta.5)* (2026-12-03): with `[Debug] Log=1` each log starts with `system:` lines (Windows version, CPU, memory, every graphics card with its driver and video memory, the desktop's display mode, which `ddraw.dll`/`dsound.dll` the game uses), for tuning to particular hardware. Every log line now hides the Windows user name (`C:\Users\<user>\...`) and the computer name; no serial numbers or hardware ids are logged.
- **No debug logs in shipped builds** *(beta.5)* (2026-12-03): every logging and dump setting ships off (`Log`, `FrameCapture`, `AutoCapture`, `FontDump`, `TextureLog`, `TextureDump`). DXWrapper's own log (`dxwrapper-<exe>.log`) stays on as DXWrapper ships it.
- **Settings file reorganised** (2026-11-28): one section per area: `[Display]`, `[Interface]`, `[Text]` (+ `[Text.Menus]`, `[Text.Screens]`, `[Text.Game]`), `[Fonts]`, `[Debug]`. **Settings files from earlier 0.2.0 development builds are not read any more**: replace yours with the shipped one.
- **The text hook is always on** (`[Debug] TextHook=0` only for troubleshooting); the font-texture switches of the development builds are gone and turn on by themselves.
- *(0.2.1)* **Conversation portrait flicker fix removed** (2026-12-06; experimental and off by default since beta.2): `[Debug] ConversationPortraitHold` is no longer read. The game's own drawing is unchanged: the portrait may still be left out for a frame at each new line, as in the original game.
- **Compressed HD textures are the default** *(beta.5)* (2026-12-03, `[Textures] Compress=1`): measured under DXWrapper, uncompressed textures cost ~170 MB more and each upload ~45 ms instead of ~3 ms, so area changes paused 3-4.5 s instead of under 1 s. `Compress=0` keeps the uncompressed textures.
- **HD textures are compressed once and cached on disk** *(beta.5)* (2026-12-03, `[Textures] DiskCache=1`): compressing at load time was ~85% of HD loading time, so each compressed texture is kept in `SoulbringerModern\texture_cache\<hash>.dxt` and read from there later; a changed pack file, palette or encoder makes it compress again. About 0.5 MB per texture. Measured: area changes went from ~0.4-1.4 s to 10-80 ms once the textures were cached.
- **HD packs with 2048 × 2048 and 4096 × 4096 files** *(beta.5)* (2026-12-03, ready for the Nexus pack's planned update): files of 1024, 2048 or 4096 pixels are recognised; `[Textures] MaxSize` (default 2048) is the largest HD texture, and larger files are averaged down to it as they load (compressed once, then from the disk cache). `MaxSize=1024` for laptops and integrated graphics. Today's pack (1024) works exactly as before. Tested in game with a test pack of 2048 and 4096 files: at the default `MaxSize=2048` it uses about 400 MB more memory than the 1024 pack (still well inside the reserve), the first visit to an area takes 2-4.5 s while textures are compressed, and the disk cache takes about 2 MB per texture (up to ~6.4 GB for a whole pack).
- **DXWrapper settings updated** *(beta.5)* (2026-12-03): `dxwrapper.ini` now lists every DXWrapper setting (its full `AllSettings.ini`) and makes the game per-monitor DPI aware (`ConfigureDpiAwareness = 5`; Windows' high-DPI override on the exe still takes precedence). Borderless fullscreen (`FullscreenWindowMode`) is off: in DXWrapper it still changes the display mode, so it did not help. `install.bat` adds the file only where there is none: to get the new settings, delete your `dxwrapper.ini` before installing.
- `HudMouse` moved to `[Debug]` (on by default); `EaxNotice` and `HideSpaceQuads` are in `[Debug]` too.

### Bundled software
All unmodified, with their licences, in the release zip's `SoulbringerModern\` folder:
- **DXWrapper 1.9.8700.25** (`ddraw.dll` stub, `dxwrapper.dll`, licence notice `License.txt`) and its settings for Soulbringer `dxwrapper.ini` *(beta.4)*, replacing **DDrawCompat v0.7.2** (bundled in beta.2 and beta.3).
- **DSOAL r699** (`dsound.dll`) and **OpenAL Soft r11050** (`dsoal-aldrv.dll`), GNU LGPL; their source is attached to each release *(beta.2)*.
- Fonts (SIL Open Font License): Soulbringer Text, Soulbringer Uncial, Soulbringer Credits, Montserrat ExtraBold, MedievalSharp, Cardo Bold. Loaded for the game only; nothing is installed in Windows.

### Developer tools
- *(0.2.1)* **Frame captures log texture coordinates** (`FrameCapture=1`): every captured draw ends in `uv <u range>, <v range> col <colour>` (its rectangle on the texture page, 0..1, and the first vertex's colour). The old `uv0` field showed only one corner and printed the screen x range by mistake.
- *(0.2.1)* **More checks in the debug log** (`Log=1`; the first two also need `[Debug] FontPlaces=1`): `place: CUT` when the game draws a text with letters left out, `place: MIXED` when text from the game's shared pool is drawn at two sizes in one frame, and `sound levels` when the music, effects or speech level, or the multiplier the game's sound code uses, changes. The `place:` lines no longer split a word where a letter overlaps the one before it (the menu font's "Q").
- **Display module, phase 0** (`sbm_display.asi`, in the zip since beta.5; `docs/DISPLAY_MODE_PLAN.md`): an early module loaded by DXWrapper (`LoadPlugins=1`, file in `scripts\`) that only logs, with `[Debug] DisplayLog=1`: DirectDraw creation on both sides of GOG's `patch.dll`, DirectDraw and surface calls, every module's window and display-settings calls with their callers, and the monitor's mode every 100 ms. Built by `build.sh`; smoke test `tests/display/smoke.sh` (Windows), core test in the replay test.
- **Display module, phase 1a** (2026-12-04, works in game; `[Debug] FmvNoModeSwitch=1`, ships 0): the opening videos play without switching the monitor to 640x480; DXWrapper is asked for the monitor's own mode, the video draws into a private 640x480 surface, and each frame is stretched into a 4:3 rectangle in the middle with black bars. Off under `Stock=1`.
- **Display module, phase 2b** (2026-12-04, works in game at 1080p on 4K; same switch): a launcher resolution below the monitor's (e.g. 1920x1080 on 3840x2160) no longer switches the monitor or lands in the top left corner: the renderer's mode is no longer treated like a video's, DXWrapper's display change is answered without switching, the game window stays over the whole monitor, and the picture is stretched over it (another aspect ratio: centred with black bars).
- **Display module, exclusive fullscreen** (2026-12-04, user's decision): `[Debug] DisplayMode=2` leaves the display to DXWrapper alone (the module only logs); the module's own handling is for borderless (0) and windowed (1). A first version that kept the devices exclusive itself (2d) was built and run, then removed.
- **Display module setting** (2026-12-04): `[Display] Mode` = `borderless` (the default), `windowed` or `exclusive` (DXWrapper alone) replaces the test switches `[Debug] FmvNoModeSwitch` and `DisplayMode`. Shipped in the zip since phase 3b (install.bat puts it in `scripts\`).
- **Display module, phase 2d** (2026-12-04, built, not yet run in game; `[Debug] DisplayMode=2` with `FmvNoModeSwitch=1`): exclusive fullscreen; the videos and logo play without a monitor switch, and the monitor switches once to the launcher's resolution when the menu starts (none when it is the monitor's own).
- **Display module, phase 2c** (2026-12-04, works in game; `[Debug] DisplayMode=1` with `FmvNoModeSwitch=1`): the game in a normal window with a title bar, fixed size (the launcher's resolution, scaled down to fit when larger than the screen), centred; the videos (4:3 with black bars) and logo play in the same window at the size remembered from the last session (`SoulbringerModern\window_size.txt`); the mouse stays inside the window while playing; after alt-tab it stays free (the title bar and its buttons can be used) until you click inside the game picture; the window keeps its place while the videos and logo play, and stays where you drag it; the mouse pointer is visible over the title bar (the game hides it only over its picture); the videos play at the launcher's resolution once that resolution has been used once (learned in `SoulbringerModern\window_modes.txt`; GOG's launcher settings); no monitor switch.
- **Display module, phase 1b** (2026-12-04, works in game; same switch): DXWrapper's Direct3D 9 device runs windowed in a borderless window covering the monitor instead of exclusive fullscreen; if Direct3D 9 refuses, exclusive fullscreen as before. The logo screen after the videos is drawn in the 4:3 rectangle (smoothly scaled) and kept on screen until the main menu's first frame; from the renderer's first frame on, the logo is part of the game's own picture, so the change to the menu flickers at most once, briefly; the module's copies of the logo are freed once the menu shows.
- `tools/hd_test_pack.py` (2026-12-03): makes a test HD pack with 2048 and 4096 files from a 1024 pack and a session log (pixels repeated, so it looks the same as the original), for testing larger packs before one exists.
- **Upload timing** *(beta.3)*: with `Log=1` and the texture log, `upload time:` lines per loading burst and per session (hashing, HD file reads, enlarging/compressing, surface writes, the renderer).
- `[Debug] TextureDxtTest` *(beta.3)*: draws a DXT1-compressed and an uncompressed copy of an HD texture side by side for 20 s, with memory figures in the log (the test that led to `Compress`).
- **HD textures, measuring** *(beta.3)* (`[Debug] TextureLog`, `TextureDump`; nothing on screen changes): a log line per new texture the game uploads (the hash an HD pack names it by), how each texture is drawn (menus/HUD or world), memory use, the graphics card's texture size limit; `TextureDump` saves every texture once for making an HD pack; `tools/texture_classes.py` sorts the game's textures into interface and world and checks a session against an HD pack.
- **Debug log** (`[Debug] Log=1`, one file per session):
  - automatic capture of every new screen (`AutoCapture`), F9 for a full frame capture;
  - hover events (every tooltip and label with its geometry and words), click events (also the game's DirectInput clicks in gameplay) with an `aim:` line per HUD click;
  - the game's text decoded back into words from the drawn glyphs;
  - `ScreenshotKey` (F11): a screenshot in `Screenshots\` paired with a frame capture;
  - font texture and surface probes; `place:` lines naming the code behind each text (`FontPlaces=1`);
  - `eax:` lines (EAX state, region changes).
- `[Debug] Stock=1`: every enhancement off at once, for reference screenshots of the unmodified game.
- `tools/sbm_log.py` reads a log (events, hover timeline, text catalogue, before/after pictures); font preview tools in `tools/`.

### Build and tests
- **GitHub Actions** builds and tests every push and pull request; a version tag creates a draft release with the zip and short notes from `docs/release-notes/<version>.md` *(beta.1)*.
- `build.sh` works in Git Bash on Windows; the zip's text files get Windows line endings once.
- **Offline regression tests** (`tests/replay/replay.py`): recorded sessions replayed through the shipped layout code in 8 HUD/aspect configurations; HUD click mapping; text decoding; text scaling; per-place fonts; text settings; font redraws; conversation, player portrait and street-talk layouts; space quads; the EAX message; the bundled third-party files and the installer's rules; *(beta.3)* the texture hash, pack index, HD loader (4x enlargement, file pool, memory budget, interface list) and DXT1 encoder, and "stock" (every setting either switched off by `Stock=1` or changing nothing on screen). Tests for fixes include a mutation check (the test must fail without the fix).

### Known issues
- Only 3840 × 2160 (16:9) has been play-tested. Other resolutions are checked offline; an in-game pass is planned. `MaxAspect` has not been tried on a real ultrawide monitor.
- Some text has no size setting of its own yet and follows its category (`[Text] Menus`, `Screens` or `Game`). The quit dialog follows `[Text] MainMenu`; its box keeps the game's size, so very large text can outgrow it. Fixed panels such as the options menu can cut off text that is too large. Character stats, Encumbrance and stack counts share one size.
- The interface font (options, stats, item descriptions) is drawn in the original letter boxes, so its letter spacing can look uneven when enlarged (planned: its own letter cells; see [docs/TEXT_SPACE_LINES.md](docs/TEXT_SPACE_LINES.md), section 7).
- World clicks in the narrow strips beside the HUD act slightly above the bar or left of the column (the game still has its HUD there).
- *(fixed in beta.5 for borderless and windowed, see New features)* With DXWrapper the screen changes resolution for the intro videos (to 640 × 480) and again at the main menu; skipping a video can flick the game out of fullscreen for a moment. DXWrapper's settings did not avoid it (DDrawCompat did). A fix of our own is planned ([docs/DISPLAY_MODE_PLAN.md](docs/DISPLAY_MODE_PLAN.md)).
- *(beta.5)* Exclusive fullscreen is DXWrapper's own (with `[Display] Mode=exclusive` the display module changes nothing): in test runs the second return from alt-tab once ended the game (DXWrapper cannot restore the lost device; [docs/KNOWN_CRASHES.md](docs/KNOWN_CRASHES.md) #3).
- *(beta.5)* An occasional access violation in `dinput8.dll` when the game quits (7 of about 58 test runs, with DXWrapper's DirectInput 8 wrapper on in the test setup; KNOWN_CRASHES #4).
- *(beta.3)* HD textures are in testing: played only in the first areas; `Compress=1` was experimental in beta.3 and is the default since.

## 0.1.1

### Fixes
- **Crash fix**: the game loads the renderer twice (a hardware check, then for real). 0.1.0 left its widescreen patch pointing into the first, unloaded copy, which could crash. The patch is now removed when the DLL unloads, and a leftover patch is recognised and re-pointed.

### Developer tools
- Debug log: F9 records one complete frame (every draw call with texture, position and depth).

### Known issues
- The UI, HUD and menus are still stretched horizontally (fixed in 0.2.0).

## 0.1.0 (withdrawn: can crash, use 0.1.1)

### New features
- Native widescreen (Hor+) for the 3D world at any aspect ratio, with accurate mouse picking.
- `install.bat` / `uninstall.bat`; `SoulbringerModern.ini` (`Widescreen`, `Log`).

### Developer tools
- Proxy `D3d7Lib.dll` forwarding every renderer call to the original (`D3d7Lib_orig.dll`), with a call log.
