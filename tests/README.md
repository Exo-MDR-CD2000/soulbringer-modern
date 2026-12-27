# Tests and tools

## Regression test: replay recorded frames

```sh
python3 tests/replay/replay.py                 # all logs in tests/data/
python3 tests/replay/replay.py my-session.log  # or any debug log with frame captures
```

It builds `tests/replay/harness.c` with your C compiler. The harness includes `src/ui_layout.inc`, the exact layout code the DLL ships. Every recorded frame is fed through it, and the results are checked: menus inside the centered 4:3 area, HUD column at the right edge, bottom bar centered, world geometry untouched. Exit code 0 means everything passed. With Pillow installed, it also writes before/after pictures next to the log.

`tests/data/` holds frame captures from real sessions (`session-<date>-<time>.log`, first line describes it; hover and text lines are stripped to keep them small). They contain only coordinates, texture IDs and call addresses, no game assets. Add new captures there when a new screen is found, so every later change is checked against it.

What is checked, for every recorded session, replayed in order (each screen three times, checking the steady frame), under 8 configurations, plus 4 with `TextScale` 250/300 (`stretched`, `split`, `right`, `center`; `split`/`right` capped at 16:10, `split` capped at 4:3; `stretched` capped at 16:10 with `Layout=0`):
- menus inside the centered 4:3 area (or the capped area with `Layout=0`)
- HUD column and bar tiles exactly where the layout puts them; black bars exactly outside the cap
- the gameplay cursor and its tooltips not moved; world geometry not moved
- tooltip boxes and their text: one-line tooltips at the cursor are scaled by `TextScale` around the cursor tip (box size, glyph size, place in the box, gap to the cursor) and kept on screen; other boxes keep their shape; text stays in place relative to its box

HUD sharpness fixes (`[Fixes]`, each in its own file, harness switches `OT`, `HT`, `MO`; `UV 1` prints texture coordinates, `HQ` lines are quads drawn by us):
- **orb tops** (`orb_tops.inc`): with `Hud=extended` drawn from the wide bar's art in the bar's bucket; in every other layout drawn again from slot 4A in the bar's bucket with 61 x 15 texels; off = the game's.
- **HUD texels** (`hud_texels.inc`): gameplay tiles that sample exactly one texel less than their space get the far edge moved one texel on; text and sprites unchanged.
- **Menu texels** (`hud_texels.inc`, `MenuTexels`): the same for a menu's six background tiles (255 x 255 -> 256 x 256); positions, gauge fill and orb sprite unchanged; the loading screen's lights in the middle of their sockets.
- **Wide inventory, character screen, item description and trade** (`wide_menus.inc`, `WM_BAR`; each with its own patches): strips, extended bar, gauge fills, compass, tooltips and the mouse over every bar button; opening and closing keep the cursor in place.
- **Wide menus** (`wide_menus.inc`, harness `WM <on> <texture ready> <slot of the main menu's first tile>`): strips and patches from slot F4 on the picture's texel grid at 16:9, 21:9 and cut at 16:10; nothing in every "off" case; the game's quads unchanged.
- **interface font spacing** (`ui_font_spacing.inc`, `[FontFixes] InterfaceSpacing`): the font selftest checks `us_width` ('0' 10 -> 9 texels, slack 1 px; 'H' and 'I' unchanged, never wider; '8' slack 2) and `us_adjust` (half of both slacks, rounded); the replay test checks the DLL wiring (`us_install` after `fpg_own_install`, the narrower cell in `fpg_redraw_ui`, spacing -1 and `1 + us_adjust` in `us_convert`) and the shipped ini.
- **text font spacing** (`text_font_spacing.inc`, `[FontFixes] NamesTooltipsSpacing`): the font selftest checks `tfs_gap` (at least both outlines: 4 3 3 2), `tfs_pair` (two bars: ink 3 page px apart, D = 18; limited to the face's distance +- 4 both ways; no meeting rows keeps the face's distance; rows 2 and 4 below still meet, within k) and `tfs_adjust` (distance x scale / k - width, rounded: -2 0 0 0 1); mutations (rows only level, no upper limit, 0 without meeting rows) fail; the replay test checks the DLL wiring (`tfs_build` after the cells in `fpg_own_layout`, `tx_scaled_hook` in all three paths of `tx_scale_font`, after the kerning is scaled; the absolute adjust in `tfs_scaled`) and the shipped ini.
- **text baseline** (`text_baseline.inc`, `[FontFixes] EvenLetterHeights`): the font selftest checks `tb_exact` (16xY at 250 %: C and N boxes end on the same baseline, 135, scaled by the same 2.5); the replay test checks the DLL wiring (`tb_glyph` after the texel rewrite in `tx_glyph`) and the shipped ini.
- **menu font overhang** (`font_overhang.inc`, `[FontFixes] MenuSpacing`): builds and runs `tests/fonts/test_font_pages.c selftest`, which now also checks an f (ink 33 px on a 26 px advance, k = 4: cell 9 units, 2 past its advance) and a j (tail 17 px left of the pen: cell starts 5 units before it), both keeping their advance (7 and 4 units), an o and a Q tail cell left alone, `fo_under`, and pairs spaced by their ink (`fo_pair`/`fo_table`: f-i and f-f get room, f-o keeps the overlap); plus the DLL's wiring (the call in `fpg_own_layout`, the per-second-letter kerning adjust in `fpg_convert`) and `MenuSpacing=1` in the shipped ini.
- **text spacing** (`text_spacing.inc`, `[FontFixes] WideTextLines`): "Strength" (character screen, menu) and "Bash" (HUD column, two font pages) from sessions 14076/17788 linked to their text object (harness `TG` notes, `TS` switch); with `TS 1` every glyph is moved by its line's anchor mapping (the game's pitch), with `TS 0` by its own centre (pitch x0.75). The anchor is the rect's centre, or the left edge two save names share. A line with a low full stop and a small high (c) sign is still one line. A two-line copy of "Strength" and a 2000 px one-line paragraph are never moved as one line; text entries (harness `TE`: "Combo1" being renamed, and a save name in its 1911 px box, 2026-12-24) are moved from their box's left edge, the save name too although its box is wider than a third of the screen; the log lines' extents and verdicts match hand-computed values; the drawing is the same with and without the log. Mutations (anchor at the rect's left edge; the old tops-only one-line rule; no long-line guard; no list anchor; small glyphs in the line test) fail.
- **subtitles and voices** (`subtitles.inc`, `voices.inc`, `tests/subtitles/test_subtitles.c`, run natively and 32-bit by the replay suite): the language table, file-name mapping and rebuilt indexes; voices: which paths are voice files, the same file in the dub's folder, the take letter; on 32-bit Windows through the test program's own imports (CreateFileA, FindFirstFileA, GetFileAttributesA, SetCurrentDirectoryA) with made-up WAVs: the dub's line, English for a line the dub lacks, another take (the dub's, then English), nothing found stays missing, writes untouched, and bare names opened inside the voice folder (as the game plays a line) answered the same way. The replay checks the DLL wiring and the Stock list.
- **main-menu copyright line** (`text_spacing.inc` `ts_copyright`, harness `TC <l> <t> <r> <b>`: the rect `tx_copy_pos` placed): in the text spacing test a 1400 px copyright line, wider than a third of the screen, is still moved as one line, by its right edge.
- **launcher saves** (`src/launcher/launcher_saves.inc`, `tests/launcher/test_launcher_core.c`, run by `tests/launcher/smoke.sh`): save.dat's five records parsed (the test folder's table), dates in a time zone, the leap day, the `deleted_saves` folder names, and clearing one row changes only its bytes.
- **brightness** (`brightness.inc`, `tests/eax/test_brightness.c`, plain C): F2/F3 steps of 5 % kept to 10-300, a press at once and held every 80 ms after 0.4 s (10 -> 300 % in 4-5 s), the band's fade, the level's text; the band (design L): the EAX notice's place, as wide as its content (letters `BR_M` from the ends), the same ends at every level, the knob moving, half the size at 1080p, the level orange inside the right margin, the plain line without the game page. The live-settings, settings-menu and Stock tests cover `[Display] Brightness`.
- **enemy name** (`text_spacing.inc` `ts_enemy`, `ui_layout.inc` `wh_line`): "Brigand" from session 28528 capture 1 (seven glyphs, harness `TG`) with `Hud=right` and `Hud=extended`: moved as one line (the game's pitch, also on the 1.8 times longer wide gauge), its rect's centre on the name box's centre (canvas 416.25), its cells' middle at canvas 438.78; `TS 0` unchanged. Mutation (each glyph moved along the wide bar by its own centre) fails.
- **item numbers** (`item_numbers.inc`): a text that meets a 3D item on a menu screen goes in front of it and stays behind tooltips, whichever comes first, also at native 4:3 (1600x1200, 2880x2160); other texts, gameplay and `IN 0` (harness switch) untouched.
- **character screen columns** (`text_spacing.inc` `ts_char`): "Strength", "Hit Points" and "9/9" (session 4896's rects) onto their column's centre, the labels also onto their boxes' middle, at 2880x2160 and 3840x2160; "Advancement Points", another screen (`WA 2 0`) and `TS 0` as the game puts them.
- **compass size** (`ui_layout.inc` `ui_compass_size`): the compass as large as at 4:3 on wider screens (also turned 30 degrees), unchanged at 2880x2160, `CompassSize` (harness `CMP`) 50-150 % of that at every shape; a tpage89 sprite at the centre orb unchanged.
- **menu bar** (`menu_orbs.inc` `mo_bar_draw`): on a 4:3 menu with the bar (2880x2160, 1600x1200, with and without a gauge fill; pillarboxed at 16:9) the gameplay bar's three tiles and orb tops from slot 4A, the menu orbs hidden; nothing with `MO 0`, on the options screen, in gameplay or without a recognised screen.
- **native 4:3:** the cursor at 2880x2160 enlarged like at 3840x2160 (the flush runs at 4:3).
- **menu buttons** (`menu_buttons.inc`): the character screen's ten - and + (white, and gold = pressed) drawn over their whole 18 x 16 sockets, texel for texel, also at native 4:3; other sprites, gameplay, `BT 0` (harness switch) and `MenuTexels=0` untouched.
- **spell orb** (`spell_orbs.inc`): the spell book's selected orb (sprite from red tile 60, u 3..63 v 0..60) drawn again from the red tiles 60-62 where the game placed it, sampled as the blue tiles there (orbs 0, 3 across a tile edge, 5, 9; MenuTexels 1 and 0); the name box's squeezed copy (blue 67 or red 61) taken out; another material, rectangle, place or tile untouched; `MO 0` as the game.
- **name box centring** (`text_spacing.inc` `ts_in_box`/`ts_dx`): a combo name centred in the sharp name box's inside (x 1511.25..1901.25 at 4K) at its size and pitch, 16 letters fitted to it less 6 px each side; `MO 0`, no box, a frame without the box after one with it, an entry elsewhere: as before.
- **menu orbs** (`menu_orbs.inc`): on the inventory screen the three bar orbs (and an orb's pressed picture from another page while the mouse button is held) are drawn again in the background's bucket with their full texels; tiles, fills, compass and gameplay frames unchanged.
- **journal text** (`journal_text.inc`, `[FontFixes] JournalSpacing`): `JS <0|1>` the setting, `JK <kind>` marks the following `TG` glyphs as journal text (1 row, 2 heading, 3 entry), `JW <kind> <width>` prints the width a text is laid out at again (1725 for the 2565 px entry at 4K 16:9, also 1725 for a 1901 px entry at 2880x2160 (4:3: the game's 460/768); 0 = kept)
- **description spacing** (`text_box.inc`, `[FontFixes] DescriptionSpacing`): `BW <l> <r> <margin> <width>` prints the width the patched line breakers wrap at (767 instead of 1030 for a 1050 px box at 4K 16:9; the game's width with `DS 0`, at 4:3 and with the layout off); `BX <l> <t> <r> <b>` notes a box as the DLL's per-line hook does. A menu frame with two lines of glyphs inside the box and one outside: with `DS 1` the glyphs inside are moved by the box's left edge (the game's pitch kept), the one outside by its centre; `DS 0` and the mutation (no box noted) move each by its centre.
- **choice highlight** (`choice_highlight.inc`, `[Interface] ChoiceHighlight`): `CS <n> <hovered> <x0 y0 x1 y1>...` (the game's reply table: count, chosen reply, rectangles), `CU <slot> <u> <v> <w> <h>` (the menu font's hyphen; slot 0 = none), `CL <0|1>`, `HV 1` (our quads printed whole), `BC <hex>` + `UV 3` (vertex colours). Checks the underline under the chosen reply's letters, the hand's four corners, page 54 and texels 9..28 x 38..59 in bucket 0, the other replies' letters at 45 %, and nothing drawn with 0, without a letterbox, with no reply chosen or no replies; without the hyphen only the hand.
- **scroll drag** (`scroll_drag.inc`, `[Interface] DragScrollBar`): `SB` (a description box drawn: scroll, lines, `+0x24`, rectangle), `MB <0|1>` (the left button as DirectInput reports it; prints whether it is hidden from the game), `SS` (the box's scroll), `C x y` (the game cursor), `DG <0|1>`. A press on the thumb hides the button until the release (also hidden); the thumb follows the cursor, the scroll is the nearest line on the game's track (431 px at 1080p: 6, then clamped to 16; line 3 with 17 lines); the game's thumb is left at the top during the drag, ours stays at its line after the release until the game draws it there, and a track click while it is out of date is taken over (16 -> 15). Beside the thumb, `DG 0` and a frame without a box (mutation) leave the click to the game.
- **scroll thumb on top** (`thumb_cover.inc`, `[Fixes] ScrollThumbOnTop`): `TO <0|1>`; the inventory's six tiles, the thumb (slot 62) and the game's black cover (slot 4D, texel 250/1, canvas 574.167-581.667 x 114.375-127.5): with `TO 1` the cover is collapsed and drawn again where the game placed it (`HQ 4D`), the thumb unchanged; the brush elsewhere, a gameplay frame and `TO 0` untouched.
- **long text** (`text_buffer.inc`): `[Fixes] LongText`. The harness simulates the renderer's vertex buffers (`RB <size>`: one per material; an AddTri that does not fit draws the buffer, printed as a `DR` block, and starts it again; `R`/`e` draw them all after the layout's flush). A menu frame with 40 text batches (2400 vertices, size 2000): with `LT 1` every glyph is drawn once where the layout places it without the simulation; `LT 0` shows the bug; the guard alone (`RF 4000`: the fix told a wrong size) moves nothing twice; mutation `TN 1` (guard off too) must move glyphs twice.
- **Options screen** (part of the dialog replay). OS enables the control redraw, OV supplies a pressed value rectangle. Covers 16 and 22 sprites, source bounds, button states, text, cursor, unknown screens, partial groups and the Quit overlay.
- **compass and dialog box** (`hud_compass.inc`, `dialog_boxes.inc`): `[Fixes] HudCompass` takes the compass sprite at rest (slot 59, texels 12-51) and draws it again in the bottom tiles' bucket after the orb tops, in gameplay (only with HudOrbTops on) and on the inventory screen; seven angles with full texels, including a separate gameplay pass. `HC 0` preserves the original draw. `[Fixes] DialogBoxes` takes the quit/load box (frame B 255 x 191 -> 256 x 192, halves C 126 x 71 -> 127 x 72) in its own flush after the save list and draws it again in the background's bucket where the game placed it; a half without the frame, a gameplay frame and `DB 0` untouched. Label tests cover 480p through 2160p, mixed glyph batches, earlier text, incomplete boxes and disabled mode. The DBS replay command supplies a sprite record for released, pressed and unknown button tests. Session 27424 also checks the three overlapping rows and volume knob before the box, button alignment, cursor, unknown and incomplete groups. The harness keeps HC and DB off for historical captures. The DLL ships with HudCompass off and DialogBoxes on.

HUD click mapping (`ui_hud_aim()` in `ui_layout.inc`: which HUD part is drawn at a screen point, and where the game has that point):
- **round trip:** HUD points on the bar and column are mapped to where they are drawn and back, for all 8 configurations at 3840×2160, 2560×1080 and 1920×1200; the result must be the same point and part. World points, points beside the moved HUD, and HUD parts not on screen must map to "world".
- **measured offsets:** at 3840×2160 `split`, the shift must equal what was measured in game (bar `480 − 0.25·x`, column `0.25·(3840 − x)`).
- **recorded clicks:** every gameplay click in a session log is replayed and printed (drawn part, the game's point, the game's hit-test, the miss in px). Logs with `aim:` lines (from the DLL) must agree with the harness to 0.5 px.
- **every named button** (from `tests/data/hud_buttons.txt`): clicked at its drawn centre, the mapping must give back the same button, in every configuration. At 3840×2160 the tests also print which buttons the game hits *without* the fix (split 27/34, right 25/34, center 5/34 today).
- **buttons:** with `tests/data/hud_buttons.txt` (`<name> x0 y0 x1 y1` per line, canvas units 640×480), each click also shows the button aimed at and the button the game hit. Until the fix is in (`STEP2_DONE = False` in `replay.py`) a mismatch is reported, not failed.

Harness commands for this: `P <x> <y>` (forward) and `U <x> <y> <col> <bar>` (inverse), printed immediately.

Text decoding (`text_decode.inc`), when the game's fonts are available (`SBM_GAME_DIR=<game folder>` or `SBM_FONT_DIR=<folder with the .fnt files>`; the fonts are game data and are not in the repo):
- every glyph of every font, stored the way the game's draw code stores it, decodes back to its character;
- a line drawn as two batches (capitals and small letters in different font textures) is joined into one catalogue line with its spaces.
Tooltip anchor: the cursor jumps 500 px between frames and the tooltip is drawn before its cursor sprite; with the live cursor (`V 1`, as in the DLL) it must still be scaled.

Harness commands: `K <dir>` (load fonts), `X <n> <material>` + n lines `u0 v0 u1 v1 u2 v2` (decode a batch; the next `B` draw gets its characters).

Game-side text scaling (`text_scale.inc`, `[Debug] TextHook=1`), with the fonts available: every font is built in memory the way the game's loader builds it (sorted records, direct table, line height, kerning), scaled at 150, 200 and 300%, and every glyph drawn the way the draw-glyph function `0x433714` draws it (corners from the pen and the record, clipping, texels one per screen pixel), then the texel rewrite runs:
- the quad is the scaled size at the scaled vertical offset, the texture rectangle is the original one; glyphs clipped at the right and top keep their original texture corner and the proportional part of the rectangle;
- advances, line height, line gap and letter spacing (the setter's −1) are scaled; scaling the same font again does nothing; a reload of the font into the same object (as the game does per screen) is scaled once, not on top of the old values;
- at 100% nothing changes; mutation check: without the texel rewrite the texture rectangles come out wrong.
Tooltip rules with game-drawn text (`Y 200`): a one-line tooltip 64 px tall above the cursor is still recognised as the cursor's tooltip (with the old fixed 40–52 px rule it is not).
Tooltips with game-drawn text at 300% and a 200% cursor (`Y 300`):
- the box never covers the cursor: a corner tooltip goes above the cursor (below it at the top of the screen), an item tooltip already clear of the cursor is unchanged;
- text inside a cursor tooltip box moves with the box only if it is the tooltip's own font: hbut text moves, a 5px slot label under the box (the COMBO case) stays;
- the name of the character under the cursor (mgrn, the recorded "Shopkeeper" frame next to the HUD column) moves with its box, every glyph by the same offset.
Harness command `b <caller> <material> <n>` + n lines `x y z rhw tu tv`: a draw with texture coordinates (for tests that need the glyph's font).

Harness commands: `Y <pct>` (game-side text scale for the tooltip rules), `Z <dir> <font> <pct> <n>` + n lines `code x y clipL clipT clipR clipB` (load, scale and draw; prints `ZF` and `ZG` lines), `N 1` (skip the texel rewrite).

Per-place fonts (`font_places.inc`, `[Debug] FontPlaces=1`; TEXT_SCALING_PLAN phase 5b), with the fonts available: 16xY is loaded the way the game loads it into its object, then every one of the 38 interface-font places gets a copy (`fp_refresh`, as the load hook does before scaling):
- each copy equals the original (records, direct table, kerning entries and pairs) and shares no memory with it;
- the original at 200%, copy 0 at 150% and copy 1 at 300% scale independently: record widths, line heights, kerning adjusts and the letter-spacing setter's −1 (run on the original, followed by the copies);
- the game reloads the font into the same object: every copy is refreshed in place (same address), scaled once (not on top of the old values) and keeps its spacing; each copy maps back to its place, the original to none;
- mutation check: a copy that shares the original's kerning (a shallow copy) must fail;
- with `SoulbringeVCnoeax.exe` / `SoulbringeVC.exe` in `SBM_GAME_DIR`: at every site the bytes are the read of the font global the DLL redirects (`8B 15 imm32` or `A1 imm32`, the global's address), followed, by kind, by a store to `+0x208`, an argument push (`mov [esp(+d8)],r32`) or a measuring use; this covers all 98 sites (16xy 38, magc 32, magc2 2, hbut 15, hbut2 3, mgrn 1, mred 1, 16xb 4, 16xx 2), and a site of an unknown global fails.
Harness command `O <dir> <font> <pctOrig> <pctA> <pctB> <mutation>` (prints `OF`, `OR`, `OP` lines).

Per-place sizes (`font_places.inc` `fp_pct`/`fp_set_pct`, `[PlaceTextScale]`; phase 5b step 2), with the fonts available: 16xY at an Interface size of 200%, places set by site address the way the ini sets them: options menu `4471BB=150`, inventory/character values `66B65E=300`, a HUD label `41E939=200`, `68A418=20` (clamped to 50), `443D38=900` (clamped to 600), `64EF68=0` (the kind's size), the cursor-tooltip place `5567BE=350`, and an address that is not a place (refused). Then the load hook as the DLL runs it (copies first, the original at the kind's size, every copy at its place's size), the spacing setter, and a reload into the same object:
- each 16xy place's copy is at its own size, every unset place at 200%; widths, line heights and the spacing setter's −1 follow that size (raw width 13 → 20 / 26 / 39 px at 150 / 200 / 300%);
- the original stays at the kind's size; a place at the kind's size equals it;
- after the reload every place has the same metrics again (scaled once);
- the largest place size (600, for the font page scale) and the tooltip-rules size (350, the largest of TooltipTextScale and the cursor-tooltip places) are reported;
- mutation check: copies scaled at the kind's size (place sizes ignored) must fail.
Harness command `J <dir> <font> <kindPct> <mutation> <n>` + n lines `site pct` (prints `JS`, `JM`, `JL`, `JP` lines).

Auto-fit fix (`tx_autofit_choice`, text_scale.inc): with a greedy word-wrap stand-in for the game's layout `0x413A64`, an enlarged mode-2 label the game broke onto two lines gets the one-line box ("Tool Tips" 75×64 → 84×32, "Sound FX"); unchanged at 100%, in mode 1, with a narrow target, for text wider than its clip, for a box already one line; mutation (one-line guard off) caught. Harness command `E <mode> <target> <clipW> <boxW> <boxH> <pct> <step> <guard> <space> <n> <w1..wn>` (prints `EF`).

Space quads ("space quads", docs/TEXT_SPACE_LINES.md): the six material-0 space quads of session 14812 capture 24 (8.063 x 0.063 px) have zero area after the flush with `SQ 1` (`[FontFixes] HideSpaceQuads=1`), a letter beside them keeps its corners, with `SQ 0` they stay as drawn; mutation (rule off) fails. Harness command `SQ <0|1>`.

Conversation layout: "player portrait" (session 7332 capture 9: the player's portrait on the left, canvas 12.7-156.7, squared at 57-705 at 4K, the box right of it moved by -239.75 with its text; NPC and player frames alternating, each on its own side; Layout=0 untouched; mutation: without the player rule the portrait stays 76-940), "conversation" (letterbox portrait squared at the top right, box follows, nothing drawn in a skipped portrait frame) and "street talk" (guards, no letterbox, session 28448: portrait drawn after its box, squared around its 4:3 centre 2117.25-2765.25 at 4K, box and text moved by the left edge's shift -65.75, also in a frame without the portrait; Layout=0 untouched).

Text settings (`ts_key` in font_places.inc: one `[Text]` section since 2026-12-06, categories `Menus`, `Screens`, `Game`; 2026-11-28): the table (parents before their items, each of the 7 font kinds sized by exactly one setting, every place a known site or load site of its item's font kind, none in two items, keys unique); the shipped ini (every setting present, `Size=200`, the rest 0, no key of the earlier development builds, `TextHook`/`HudMouse`/`FontPlaces` only in `[Debug]`, `TextHook=1`); and the sizes: the harness against a separate Python implementation of the lookup (item → its category (`Menus`/`Screens`/`Game`) → `Size` → 200, clamped 50–600; an item's places get their own size only when it differs from their font kind's) on an empty ini, a worked case also checked by hand (e.g. Conversations follow `[Text] Game`, not `[Text] Menus`), 40 random settings, a `[PlaceTextScale]` override after the items, place names by load site, the tooltip rules following `Names`, the save list's four places and the save name entry (`660017`, 2026-12-24) all at `SaveList`. Font files (`[Fonts] Names`/`Menu` = `<file>`): face name and weight read from six bundled fonts (Soulbringer Text 300, Soulbringer Uncial 400, MedievalSharp 500, Montserrat ExtraBold 800, Cardo 700, Soulbringer Credits 400), a text file refused. Harness commands `I <n>` + n lines `<Section>/<Key> <pct>`, then `IP <site> <pct>` … `IP 0 0` (prints `IG`, `IK`, `IT`, `IS`, `IL`, `IM`), and `f <path>` (prints `FN <weight> <face>`).

UI 3D models (inventory items, the HUD weapon icon): in a 16:9 menu every model triangle must be scaled by 4H/3W, the game's width-based size brought back to the 4:3 area (as at 1024×768).

Tooltip checks in the session replays follow the 2026-11-23 rule that keeps a box off the enlarged cursor (corner tooltips end 6 px above it, below if there is no room; item tooltips start 6 px below it): the expected position includes that move.

HUD mouse fix (`ui_hud_mouse()`, `[Debug] HudMouse=1`, the default), with the harness playing the game's mouse update (`Q <mode> <col> <bar>`, `C <x> <y>`, `D <dx> <dy> <btn> <drag>`), for every configuration at 16:9, 21:9 and 16:10:
- each of the 34 buttons, reached by moving the real mouse onto its drawn centre, puts the game's cursor on that button;
- sweeps across the bar and the column, out and back, end exactly where expected (no drift, no sticking at the ends);
- menus and right-button camera drag pass the movement through;
- the gameplay cursor sprite is drawn at the real mouse.
Clicks recorded with the fix (`hud mouse: real (x,y), game cursor (x,y)` after a click) must hit the button drawn under the real mouse.

The harness can also run the debug-log code (`G 1` in its input), which prints hover events for recorded frames on stderr.

Mouse speed (`src/mouse_speed.inc`, `tests/mouse/test_mouse_speed.c`, replay "mouse speed"; 2026-12-11): the factor from `MouseSpeed` (clamped 10-800 %) and `MouseSpeedFollowsScreen` (x height / 1080), 100 % exactly unchanged, 1000 single counts at 10-800 % summing within a pixel of the exact distance both ways (the carried fraction), 50 % giving 0 1 0 1, 150 % each count 1-2 px, sign symmetry, a reversal dropping the carried fraction, a factor change clearing it, the right-drag camera at the game's speed with `CameraSpeed` 100 and at its own factor otherwise (250 % and 50 % on both axes, no screen scaling, MouseSpeed not applied), large moves; plus the wiring (`ms_apply` before `ui_hud_mouse` in `di_get_state`, the include, Stock, the hook without the layout).

EAX notice (`src/eax_notice.inc`, plain-C part, `tests/eax/test_eax_notice.c`, run by the replay suite): the message per state (EAX on with or without DSOAL, DSOAL but EAX off, nothing without DSOAL), `EaxNotice` seconds (clamped to 1-60; checked at 1, 5 and 10 s) with a fade over the last 0.6 s that never brightens, the banner's texts (title and DSOAL tag, `en_parts`) and its quads (`en_banner`, 2026-12-11: the settings menu's title bar; band as wide as title + tag + margins, centred at the top at 5 %, soft ends with alpha 0 at the edge, title and tag centred and on whole pixels inside the band, with and without the tag, 1:1 at 2160 px high, half at 1080, the fade in every alpha, halved vertex colours, flat-UI depth). Extended HUD (`[Interface] Hud=extended`, the native 16:9 HUD): one 4K gameplay frame (capture 19) replayed with the extended bar on (harness `w 1` with `Hud=right`): the game's bar tiles and fills collapsed, our bar and fills from slot `F3` at the expected places, orb tops, compass and the enemy name moved by the knot map, the `HudMouse` round trip, the centre orb at 1920; 21:9 capped to 16:9; off at 16:10, `split`, `Layout=0`, plain `right`. The shipped art in `dist/hud` is loaded through the harness command `a` and must give the same checksums (a changed texel caught; `make_release.sh` packs it). With `SBM_GAME_DIR` the harness command `k` rebuilds the bar from the game's pages and checks the checksums, and a one-texel change must be caught.

Not covered offline: the texture slot, GDI and drawing in game.

Texture log and HD loader (replay test "texture log and HD loader"; `tests/textures/test_texture_log.c` includes the plain-C parts of `src/texture_log.inc`, `src/texture_hd.inc`, `src/texture_dxt.inc` and `src/texture_color.inc`): FNV-1a 64 against the published test vectors and against Python's own hash of a 64 KB buffer (the pack's file names), pack file names (16 hex digits + `.raw`, any case), bytes per pixel by format code, the sorted pack index (3,220 names, a hash in both folders), the table of textures seen (full at 7/8), draw classes from rhw, memory sums, which slots are followed (never the font pages or `0xF0`); nearest 4x enlargement (8-bit, 16-bit, non-square), the interface list (comments, upper case, bad lines), the file pool (least recently used, failed reads, 1,000 files through 3 blocks), the memory budget; the DXT1 encoder (solid blocks exact including black, transparent, mixed, two colours, gradients with a bounded error, originals enlarged 4x pixel-exact for 16-bit and 8-bit through the palette, whole-texture transparency). Also: the shipped ini's `[Textures]` and texture `[Debug]` keys, the imports, `dist/textures_interface.txt` (well-formed, no duplicates) and its packing. Mutations caught: font slots not excluded, most-recent pool replacement, no endpoint search, black without index 1. Not covered offline: the renderer's slots, reading pack files, surface writes and drawing in game (sessions in TEXTURE_LOADER_PLAN 6a/6b).

HD extended bar (replay test "wide bar", 2026-12-26; harness command `HK <k>`): made-up pages build the 1x atlas (`wh_build_art`, `wh_build`), then the HD texture at 2x/4x/8x from the same art k times larger (`wh_build_hd_art`) and from pages k times larger (`wh_build_hd_pages`); every bar and fill texel read back through `wh_uv` (the split layout: bar columns 512-1023 in rows 80-159, fills from row 160) must match. Also: `dist/textures_hud.txt` = tpage73-77 .b16/.bin, packed by `make_release.sh`, `WH_HD_T74`/`WH_HD_T77` equal its hashes, `tools/hud_art.py selftest` (export layout, raw format, sizes). Mutation caught: one HD art texel changed. Not covered offline: reading the pack or `HDTextures\hud\`, the DXT1 slot, drawing in game.

Stock (replay test "stock"): every setting the DLL reads (`GetPrivateProfile*A` in `src/`) must be classified as switched off by `[Debug] Stock=1` (assigned in the Stock block of `init()`, or switched off where it is read), only mattering while such a feature is on, or recording/measuring only; each "off" setting must really be assigned in the Stock block; text sizes forced to 100 %. Mutations caught: the EAX message left on, a new unclassified setting.

Third-party bundle (replay test "third-party bundle"; since phase 3b also the display module: `build/sbm_display.asi` packed, `install.bat` copying it to `scripts\` and switching `LoadPlugins` on only in a `dxwrapper.ini` it installed (marker), `uninstall.bat` removing it, `dxwrapper.ini` `LoadPlugins = 1`, the shipped `[Display] Mode=borderless`; DXWrapper in `third_party/dxwrapper/`: `ddraw.dll` (stub) and `dxwrapper.dll` 32-bit with the SHA-256s in its README, its `License.txt`, `dxwrapper.ini` with the Soulbringer settings (`Dd7to9`, `SingleProcAffinity`, `EnableVSync`, `LimitPerFrameFPS` 60, `ConfigureDpiAwareness` 5; `FullscreenWindowMode`, `EnableDsoundWrapper`, `HandleExceptions`, `DDrawCompat` off) packed and installed only where there is none, never removed, marker and `noddraw` in the batch files, an earlier install's DDrawCompat marker handled, and files the player already had kept as theirs). DSOAL (`third_party/dsoal/`): both DLLs present, 32-bit and with the SHA-256 named in its README.md; the six licence files; the commit ids on line 3 of the version files (the release workflow attaches the source of those commits); `make_release.sh` packs the DLLs and licences; `install.bat` uses the marker, the foreign-`dsound.dll` check and `noeax`; `uninstall.bat` checks the marker. The Visual C++ runtime check (2026-12-01): `install.bat` names the four runtime files, `SysWOW64` and Microsoft's download link, and checks before copying DSOAL; run on a fake game folder with `SBM_RUNTIME_DIR` pointing at test folders: runtime present (installed), missing (error, not installed), missing after an earlier install (ours removed), only `msvcp140_atomic_wait.dll` missing (named in the error). The batch files themselves were run on a fake game folder (2026-11-28: clean install, reinstall, uninstall, a foreign `dsound.dll` kept on install and uninstall, `noeax`). No path through `%...%` (`%CD%`, `%~dp0`, `%WINDIR%` and the like) inside a `( )` block of either batch file (2026-12-07: a `)` in the path, as in `C:\Program Files (x86)`, ends the block and cmd stops before line 1; paths in blocks are read as `!...!`), with a mutation case (the 0.2.3 line `echo %CD%` in a block must be found).

The HUD mouse test also opens the settings menu (harness `MK 1`): the game's cursor rests on the empty bar spot (canvas 153, 478, on no button) wherever the real mouse goes, the cursor is drawn at the real mouse, and after `MK 0` the game's cursor is back at the real point.

Settings menu (replay test "settings menu"; `tests/menu/test_settings_menu.c`): the Text page (groups, Up/Down through every row, the pointer on groups, preset buttons and rows: `sm_tgrp*`, `sm_tnext`, `sm_text_hit`) and the presets (`text_presets.inc`: names, UHD = the sizes tuned at 4K, QHD and FHD the same share of the screen), text sizes follow/own, steps per row and range (`sm_stepr`), knob position for any range (`sm_knob_xr`), key repeat, the sliding tab strip (`sm_tab_win`), the page table's sanity (row kinds, ranges, units `%`/`px`/`s`/`MB`, switches 0/1, choices' options and default, headings with a row under them, one Text page), choice options (`sm_opt`, `sm_opt_count`, `sm_opt_find`), Up/Down skipping headings (`sm_next_sel`), long labels made smaller (`sm_fit_em`), the first-fit packer with its shelves beside the frame art (`sm_pack`), descriptions from ini comments (`sm_desc_line`/`sm_desc_text`: block above the key, a choice's value line with its continuation, `Key:` prefixes, `---` headers, other sections), word wrap with "..." (`sm_wrap`), the C4 mouse: what the pointer is on (`sm_hit`: outside, close button, tabs and end prompts, headings, knob vs rail, choice arrows, switch halves) and a knob's value from its place (`sm_knob_val`, the inverse of `sm_knob_xr`, snapped to the step), the 88 % layout (18 rows, every page fits), the panel's place at 4K, 1440p, 1080p, 1920x1200, 1680x1050 and 1024x768 (`sm_place`: inside the screen and a 4:3 area, centred on whole pixels, 1:1 at 2160 lines, smallest text at least 12 px at 1080p), every row's description in the shipped ini (DXWrapper's rows: their own, short, key left out) and one for every option of a choice; the replay also checks each page row (`SM_SL`/`SM_SW`/`SM_CH`) is a shipped-ini key with its default and is in one of the `Stock` lists (`stock_lists`), each DXWrapper row (`SM_XSW`/`SM_XCH`) is a key of the shipped `dxwrapper.ini` with its default and in no Stock list, required DXWrapper settings are never offered, the tab order is Graphics, Interface, Text, Font fixes, Fixes, Textures, Sound, About (its rows: no key, a text, a description of at most 240 characters), a live one has `live_settings.inc`'s range, every live setting outside `[Debug]` has a row, and the DLL's wiring (MenuKey, Stock, input hidden).

## Reading a debug log

```sh
python3 tools/sbm_log.py SoulbringerModern\logs\2026-12-03_00-48-11_SoulbringeVCnoeax_1234.log
```

Lists the session events (new screens, menu/game switches, mouse clicks), a **hover timeline** (every tooltip or object label: cursor, box size and offset from the cursor, text size, glyph height, margins, the words, the world draw calls under the cursor), a summary of the sizes seen, and the **text catalogue** (each distinct string, its font, and the code that drew it). Draws every frame capture as it was drawn by the game and as placed by the layout, using the layout decisions the DLL recorded in game.

Not covered offline: DirectInput (the click hook) and the in-memory widescreen patch. Those need a run in the game.

## Recording a session

Set `Log=1` in `SoulbringerModern.ini` (in the game folder); the log is written to `SoulbringerModern\logs\<date>_<time>_<exe>_<pid>.log`. Frame captures need `FrameCapture=1` too (off by default since 2026-12-03: they are ~95% of a log's size). With `AutoCapture=1` (the default), every new screen is captured once, automatically, when it has been steady for 8 frames. F9 forces a capture of the current screen. **F11** (`ScreenshotKey`) saves a screenshot to `Screenshots\SBM_<pid>_<n>.bmp` in the game folder and (with `FrameCapture=1`) a frame capture of the same frame; no need to press F9 as well. Each captured draw line ends in `uv <u min>..<u max>, <v min>..<v max> col <ARGB>` (texture coordinates over its vertices, 0..1 of the slot; multiply by the page size for texels; material `m=` is the texture slot, whose page the `texture class:` / `texture: new` hash names in `dist/textures_interface.txt`).

Pathfinding fix (replay test "pathfinding fix"; `tests/ai/test_ai_fix.c`): GOG's six `ai.dll` hooks recognised as GOG's jump to its handler, `ai.dll`'s own bytes, or unknown (then nothing is changed: wrong handler, a foreign jump, no `patch.dll`, a different `ai.dll`); the bytes put back match the game's `data\ai.dll` when `SBM_GAME_DIR` is set; the DLL applies it and undoes it on unload.

The log starts with `system:` lines (the PC's specs) and hides the user and computer names in every line (`<user>`, `<pc>`; `tests/log/test_sysinfo.c`).

Useful lines in a log:

| Line | Meaning |
|---|---|
| `event: screen XXXXXXXX stable (...)` | a new screen; followed by an auto capture |
| `event: mode menu -> game` | switch between full-screen menus and gameplay |
| `event: hover "..."` + `box`/`text`/`under cursor` | a tooltip or object label appeared or changed |
| `event: click L (di)` | mouse press; `os` = Windows (menus), `di` = DirectInput (gameplay) |
| `text: "Combo screen" font 16xB at (x,y) size w x h` | a line of text seen for the first time, decoded from the glyphs |
| `chars "Combo scr" font 16xB` (in captures) | the characters of one glyph batch, in draw order |
| `aim: drawn hud-bar -> game point ... miss N px` | gameplay click: the HUD part drawn under the cursor, where the game has it, and how far the game's hit-test is off |
| `event: screenshot N (capture M) saved ...` | an F11 screenshot and the frame capture (`FRAME CAPTURE M`) of the same frame; `WARNING: image is black` if the fullscreen mode hid it from GDI |
| `event: click result ...` | what a click did 20 frames later: `opened a menu`, `back to game`, `screen changed` (may be just a tooltip), `no change` |
| `event: DirectInput device ...` / `mouse buttons hooked` | the click hook found the game's mouse |
| `text: "..."` | a distinct string and the code that drew it; `~` = UTF-16 game text |

To add a session to the tests: copy the log to `tests/data/session-<date>-<time>.log`, put a one-line `# description` at the top, drop `text:` and `event: hover` lines, and run the replay.


## Session checklist: text (step 3)

With `Log=1`, visit each of these and rest the cursor a moment; press F11 on each so the screenshot can be compared with the decoded text:
1. Gameplay: hover a few HUD buttons (bar and column), a world object with a label, an NPC.
2. The column's move slots (CUT, CUT LOW, COMBO) and any HUD numbers.
3. A conversation (wrapped text beside the portrait).
4. Inventory, character, options and journal screens (hover items and buttons).
5. Save/load screen, loading screen with the level name.
6. Anything with a multi-line panel (item descriptions, spell info).

## Session checklist: game-drawn text (step 3 phase 3; the text hook is always on since 2026-11-28)

`[Debug] Log=1` in `SoulbringerModern.ini`, `[Text] Size=200`. Start the game and check, with F11 on each:
1. The log has `text hook: installed` and a `text hook: ... font ... scaled` line per font (note any `already loaded` or `not scaled` lines).
2. Main menu, options: text is larger and the letters are right (no garbled or cut glyphs).
3. Gameplay: hover HUD buttons (tooltip box grows with its text, sits next to the cursor), a world label, an NPC; the HUD slot labels (CUT, COMBO).
4. Open a chest or door: the message above the HUD.
5. Inventory: item tooltips; character and journal screens.
6. A conversation and a multi-line panel: wrapping at the larger size, or text cut off at the bottom (expected for fixed panels, phase 4).
If anything crashes or looks broken, set `[Debug] TextHook=0` to get the game's own text layout.

## HD font pages (offline)

Own metrics (step 5): `tools/font_preview.py … --own-metrics` writes the face's metrics for every em size, runs `test_font_pages layout` (em size, new cells, packing; checks: every cell packed, a free texel to every other glyph, no overlaps, line height kept) and builds the pages into the new cells (`build … newcells.txt`).


`src/font_pages.inc` is tested on its own (no game data needed):

```sh
cc -O2 -o /tmp/test_font_pages tests/fonts/test_font_pages.c -Isrc && /tmp/test_font_pages selftest   # SELFTEST PASSED
```

Credits font (`[Fonts] Credits`, 2026-11-27): `python3 tools/credits_font_preview.py --game <folder> --out <dir>` renders the face's glyphs at the em `fpg_ui_em` picks ('H' 19 texels x k) and runs `test_font_pages credits`: 191 records, 'H' on 4E, fill FCFCFC, every given glyph drawn with fill (at most 2 kept: '~'), codes the face lacks unchanged, nothing outside cred's rectangles changed (CREDITS PASSED); writes an original-vs-redrawn preview. The replay suite runs it ("credits font") and checks `CreditsFont=Credits`, the font and its licence in `dist/fonts` and the release list.

Combat numbers (`[Fonts] Numbers`, 2026-11-27): `python3 tools/number_font_preview.py --game <folder> --out <dir>` renders the 13 glyphs at the em `fpg_num_em` picks and runs `test_font_pages numbers`: colours yellow/red (numr) and green/dark green (numg) from the pages, baseline row 12, '8' 6 texels tall, all 26 glyphs drawn with fill, nothing outside the two fonts' rectangles changed (NUMBERS PASSED); writes an original-vs-redrawn preview. The replay suite runs it ("number font") and checks `NumberFont=Montserrat` in the shipped ini.

Outline room (`FpgStyle.edgeClip`, 2026-11-27): the selftest draws a letter as wide as its cell with a k/2 outline; without the flag the ink is condensed by 2 × outline, with it the ink keeps the full width (k = 2–4).

Interface font in layers (`[Fonts] Interface`): the selftest checks `fpg_glyph_layers` on a synthetic letter (face on top, shade band at the bottom, line and outer rings, nothing outside the rectangle, cut-out transparent, no ink → untouched, lowercase → capitals). With a `Log=1` session's page dumps and the game's `data\*.fnt` in one folder, `python3 tools/ui_font_preview.py --game <folder> --face dist/fonts/Montserrat-ExtraBold.ttf --out <dir> --k 4 --scale 3.0` renders the glyphs, runs `test_font_pages ui` (colours from the pages: 16xY yellow/red, 16xX cut out; every glyph drawn with ink; nothing outside the three fonts' rectangles changed: UI PASSED) and writes before/after previews.

Conversation (2026-11-26): harness `e` = EndFrame (flush + `ui_conv_end`), `HQ <material> <x0> <x1>` = a quad drawn by the proxy (`ui_draw_quad`); replay test "conversation" builds frames from session 20048 capture 12 (letterbox, dialogue box, portrait, a glyph) and checks the square portrait at the top right (3077.25-3725.25), the box and text moved by +259.25, no quad of ours in a frame without the portrait (the portrait hold was removed 2026-12-06), nothing with Layout=0. In game: talk to an NPC through several lines; the log's `conversation:` lines name every frame range where the game skipped the portrait.

Menu places (2026-11-26): harness `M <W> <H> <w> <h> <maxPct>` prints the main-menu copyright position (`tx_copyright_xy`: right edge at 897/1024 of the width, bottom at 756/768, as at 1024×768) and the save-list date's "..." limit (`tx_date_limit`: 200 px × the largest text size); replay test "menu places" checks the numbers of sessions 24680 and 16048 and the 1024×768 case.

Menu font (`[Fonts] Menu`): `tools/menu_font_preview.py --game <folder> --face dist/fonts/SoulbringerUncial-Regular.ttf --face dist/fonts/MedievalSharp-Regular.ttf --with-journal [--name-face <ttf>] --out <dir>` writes own-metrics tables ("SBM3": any of phil/hbut/magc/mgrn/mred, PIL metrics; `--name-face` adds mgrn/mred, as `[UI] NameFont=Custom`; glyphs not in a face keep their original rectangles, as in the DLL), runs `test_font_pages layout` (the DLL's em choice, new cells, packing; fails if a cell is not packed, touches another font, or the line height changes) and draws menu words from the new cells next to the original letters (`menu_font_preview.png`). The replay suite runs it as "menu font" (with `SBM_GAME_DIR`), and checks the shipped ini (`MenuFont=EagleLake`), the release file list, and that Soulbringer Uncial's digits are lining (all on the baseline, one height). `tools/make_menu_font.py` rebuilds that font from `EagleLake-Regular.ttf`.

With the dumps of a `Log=1` session (`SBM_fontpage_*.raw`, `SBM_palette.raw`) and the game's `data\*.fnt` in one folder, `tools/font_preview.py --game <folder> --out <dir> --face NAME=font.ttf …` builds the pages for each face through the same C code (`test_font_pages build`, which checks: nothing outside the phil/hbut rectangles or in the other fonts changes, every redrawn glyph has ink, 'H'/'x'/'n' on the baseline) and writes `preview_phil.png` / `preview_hbut.png`.

## Session checklist: per-place fonts (`FontPlaces=1`, TEXT_SCALING_PLAN phase 5b, steps 1 and 3)

Settings: `[Debug] Log=1`, `FontPlaces=1` (everything else as you play). Nothing should look different: every place still draws at its setting's size. The log names the font copy behind every new piece of text, so the session only needs to **show every screen once**; take one F11 on each so a screen can be matched to its lines:

1. Main menu, then the save/load list, then the options menu (open each options page/tab).
2. Load a save. In gameplay: hover the HUD column move slots (CUT, CUT LOW, COMBO…), select a different move, hover the bar.
3. Inventory: items with stack counts, gold, encumbrance; hover an item.
4. Character screen (stats and their numbers), journal, map if it has text.
5. Talk to someone (conversation), pick up an item ("Gained object"), open an empty chest ("Empty.").
6. Quit from the menu (quit dialog).

Step 3 (naming session with first sizes): the same tour, with a few item sizes, e.g. `[Text] Options=150`, `Character=300`, `HudLabels=250`, `PlaceNames=300`. Check: only those screens change size (the selected HUD move label too); their text still fits and wraps inside its panel; every other place looks as before. The log's startup lines list the sizes set (`text sizes by place: OptionsTextScale=150 …`) and each sized copy (`copy for place 4471BB font 16xY.fnt … at 150% (place size): scaled`). Places not seen yet that the session should reach: a **conversation** (magc), the quit dialog, the map, place names, a pick-up message (mred).

Report anything that looks different, cut off or wrong (it should not, apart from sized places), and any crash. Afterwards: the `place:` lines (`place: 16xy copy@4291A8 "Strength"`, or `place: hbut obj 3F981140 by 6721CF "…"` for fonts without copies) give the place map; `16xy obj … by 67FBA4` lines are 16xy text that still uses the shared original (a place not redirected yet).

## Session checklists: HD fonts (`docs/HD_FONTS_PLAN.md`, section 5)

The plan's step table is the source; these are the in-game parts.
- **Step 1b, texture-format list** (`Log=1`, nothing visible changes): start, main menu, quit. Check: `format list: texture N: code …` lines, one per format the renderer can create, plus the converters line.
- **Step 1, surface probe** (`Log=1`, nothing visible changes): start, main menu, load a save, open the journal, alt-tab out and back, open the journal again, quit. Check: the log has `font surface:` lines for slots 4E–51 with the surface format, an `upload … surface sum` line per upload, any `LOST`/`restored` lines around the alt-tab, and `SBM_fontsurf_4E…51.raw` plus `SBM_palette.raw` appear in the game folder. Offline: `python3 tools/font_surface.py <game folder>` decodes each surface, compares every texel with the palette colour of its index and writes PNGs (`--selftest` checks the reader with synthetic 4444 and colour-keyed 565 pages).
- **Step 3, larger pages** (development builds before 2026-11-28; `[Debug] FontPages=1`, `Log=1`, no redraw): F11 on the main menu, a HUD tooltip, an inventory tooltip and the journal (twice), then quit. Text must show the same letters in the same places as before (with `TextHook=1` they may look a little crisper or differently soft: the page is enlarged with nearest sampling instead of being magnified bilinearly at draw time); nothing missing, garbled, dark-fringed or boxed. Log: `font pages: on`, one `upload enlarged` line per slot, `font surface: slot 4E created … 512x512 … 32 bits … A FF000000`. Offline: `tools/font_surface.py <game folder>` must explain 100% of the texels (the 512² surfaces against the 256² indices).
- **Step 4, redraw** (development builds before 2026-11-28; now `[Fonts] Tooltips`/`Journal`; then `[Debug] FontPages=1`, `FontRedraw=phil,hbut`, `Log=1`; log: `font redraw:` lines with the face GDI gave and glyphs redrawn per page): F11 on the journal, HUD tooltips, inventory tooltips, a place name, a chest/door message; alt-tab and back; journal again. Report anything garbled, cut off or misplaced.

## Session checklist: brightness keys

1. Start the game with `Log=1`: the log has `brightness: gamma object ... taken over` and `brightness: 100 % given to the gamma object` (or the saved level).
2. Tap F3 once: the band at the top (Brightness, the slider, a large orange "105 %"), one step brighter; tap F2: back to 100, the knob on the pale mark.
3. Hold F3: one step, a short pause, then steady steps to 300 % (about 4 s from 10), and no further; hold F2 to 10 %: dark but never black.
4. Let go and restart: the same level; `[Display] Brightness` in `SoulbringerModern.ini` has it. The F10 menu's Brightness slider moves it live.
5. Both with `PathfindingFix=1` and `0`; at 1080p and 4K.

## Session checklist: EAX (DSOAL)

1. `install.bat` (or DSOAL's `dsound.dll` + `dsoal-aldrv.dll` in the game folder); the launcher's EAX option **off**.
2. Start the game: a banner "EAX 2.0 on" with a DSOAL tag at the top of the screen for `EaxNotice` seconds (5); with `Log=1` the log has `eax: on, version 2.0` and `eax notice: "EAX 2.0 on (DSOAL)" shown for 5 s`.
3. To see the reverb settings themselves, DSOAL's log at level **4** (`DSOAL_LOGLEVEL=4`, `DSOAL_LOGFILE=<path>`; DSOAL adds 1 to the value, so 3 = Trace shows only `BufferProp::QuerySupport`, 4 = Debug adds `BufferProp::Set`), optionally `ALSOFT_LOGLEVEL=3`, `ALSOFT_LOGFILE=<path>`. Load a save and walk between two places with different reverb (outdoors, a building), 1-2 minutes: the file grows ~65 MB in that time.
4. Expect: `BufferProp::QuerySupport(DSPROPSETID_EAX20_ListenerProperties, 0x1, …)` on the real device; after every `eax: region N` in our log, `BufferProp::Set(DSPROPSETID_EAX20_ListenerProperties, 0x8000000b …)` with a data pointer `0x34FA15C + N x 0x3C`; `Listener3D::CommitDeferredSettings` within the next frame; no `err:`/`warn:`/`fixme:` lines about EAX. (DEVLOG 2026-11-30, session 30896.)

## Session checklist: HD textures, phase 0 (measuring build; `docs/TEXTURE_LOADER_PLAN.md` section 6)

Nothing on screen changes. In `SoulbringerModern.ini` `[Debug]`: `Log=1`, `TextureLog=1`, `TextureDump=1`. No HD pack has to be in the game folder: the hashes are compared with the pack wherever it is, offline.
1. Start the game; main menu, options, back.
2. Load a save; open the inventory, the journal, the map, the character screen; close them.
3. Walk through two or three areas (an indoor and an outdoor one), talk to someone, fight once if one comes up.
4. Save, load, alt-tab out and back; 15-20 minutes in all; quit through the menu (the unload writes the final counts).

Check in the log: `textures: Direct3D 7 device … texture size … .. W x H`, `textures: N slots created`, the three `memory:` lines around the texture creation, `texture: new <hash> …` lines, `texture class:` lines, `memory: … every 60 s` and `after N uploads` lines, the final `textures: unload: …` line; `texture: slot … created after start-up` and `uploaded … within a second` lines if the game does either. The dump: `SoulbringerModern\texture_dump\` with `<hash>.raw` files, `index.txt` and `palette_*.raw`.

Offline:
```
python tools/texture_classes.py --game <game folder> --log <session log> --pack <folder with the pack's hd\ and hd_b16\>
```
prints how many uploaded textures the pack has (8-bit, 16-bit), the disagreements between the file-name classes and how the textures were drawn, and (with `--write dist/textures_interface.txt`) writes the interface list; `--write-portraits dist/textures_portraits.txt` writes the portrait list (every texture of `data\ports\`, `[Textures] Portraits`).

## Session checklist: HD textures, phase 1 (the loader)

An HD pack: its `hd\` and `hd_b16\` in `HDTextures\` in the game folder (the default), or in `[Textures] PackDir=<folder>`; the log names the folder found (`textures: HD pack in ...`); `SoulbringerModern\textures_interface.txt` in place; `[Textures] Interface=1`, `World=1`; `Log=1` (`TextureLog=1` optional).
1. Start: the log has `hd textures: on (...) ... up to N slots enlarged 4x`, `hd textures: interface list: N textures`, `hd textures: N slots enlarged 4x`, and the `memory:` lines around the texture creation (compare with phase 0: +30 / +18 MB committed).
2. Main menu, options, inventory, journal, map: HD (smooth edges, no stair-steps), nothing garbled, misplaced or missing; the HD fonts unchanged.
3. Gameplay: the HUD bar in HD; two or three areas (the jetty, Allis's shack, a town), a conversation, a fight; F11 screenshots of each.
4. `Interface=1 World=0`, then `Interface=0 World=1`: each restart shows HD only where switched on. Both 0 = the original game.
5. Long session (later, phase 2): `memory:` lines flat after the first visit to each area; the final `hd textures:` line (HD / original counts, file errors).

## Session checklist: disk cache (`[Textures] DiskCache`)

With `Log=1` and `TextureLog=1`, `Compress=1`, `DiskCache=1`: empty or delete `SoulbringerModern\texture_cache\`, play a route (10-15 minutes, the same save), quit through the menu; then play the same route again. First session: `hd textures: disk cache ...` at start-up, the summary line with `0 from the disk cache` and `N written`, and one `.dxt` file per HD texture (~0.5 MB each). Second session: nearly all HD textures `from the disk cache`, few `read and compressed`, `enlarge/compress` in the `upload time:` lines close to zero and the bursts at area changes much shorter. On screen: the same textures as in the first session, nothing garbled or with wrong colours. Then change one pack file (copy another file of the same size over it): that texture is compressed again and its cache file rewritten.

## Playthrough checklist: full color textures (`[Textures] FullColor`)

A full playthrough with `FullColor=1`, `Log=1` and `TextureLog=1`, without an HD pack, before it can be on by default. Look for: the log line `full color: 113 of the game's textures ...` at start-up; the `memory:` lines (free memory and largest block must not keep falling from area to area; first session: ~580 MB free, largest block 388 MB); no out-of-memory message or crash (KNOWN_CRASHES), no texture drawn wrong. If something fails, repeat the same save with `FullColor=0`.

## Session checklist: compressed HD textures (`[Textures] Compress`)

Two sessions of the same route (the HD phase 1 checklist above, 10-15 minutes, the same save, quitting through the menu): one with `Compress=0`, one with `Compress=1`. Compare in the logs: the `upload time:` lines (per burst and per session: hash, HD file read, enlarge/compress, our surface writes, the renderer), the `memory:` lines during play, and `hd textures: ... slots enlarged ... (DXT1 ...)`. On screen with `Compress=1`: everything HD as before; transparent parts (HUD pieces, foliage, item pictures) with clean edges, no black or coloured fringes; nothing garbled, missing or stale after area changes and alt-tab.

## Session checklist: compressed textures (DXT1) test

`[Debug] TextureDxtTest=1` (with the HD pack reachable, `Log=1`). Start the game: for 20 seconds two copies of the main-menu tile (the blue star ring) are drawn at the top left: **left DXT1, right the current 16-bit format**, each with a test square in its top-left corner (red, green, blue, and a see-through quarter). Take an F11 screenshot while they show; look for: the left one shown at all, colours and edges compared with the right one, the see-through quarter see-through in both. Quit; the log has `dxt test:` lines (created, record, lock, Load, committed memory per slot).

## Session checklist: other resolutions (deferred)

Not now: the current focus is 3840×2160 at 16:9 (see ROADMAP "Later: resolution pass"). Everything above has been play-tested at 3840×2160 only. For each of 1920×1080, 2560×1440 and a 16:10 mode (e.g. 1920×1200), set the resolution in the game launcher, keep `Log=1`, and do a short session (F11 on each):
1. Main menu and options screen (pillarbox, menu tooltips).
2. Gameplay: hover and click each HUD button on the bar and the column (`[Interface] Hud=split`, then `right`), hover a labelled object.
3. Inventory: hover items, including the rightmost column (item tooltips over their own cell).
4. A conversation and a multi-line panel.
Replaying these sessions adds real captures at that resolution to the tests (today all recorded captures are 4K; the 16:10 and 21:9 checks are synthetic).


## Display module (`docs/DISPLAY_MODE_PLAN.md`)

- **Offline:** `tests/display/test_display_core.c` (run by the replay test): which function starts are hooked and how (hot-patch, chained onto a hook already there, trampoline, left alone), DirectDraw interface ids, call counts, DEVMODE A/W fields; phase 1a: the 4:3 rectangle for common screens and odd sizes, emulate or pass through, descriptions rewritten to the emulated size; phase 1b: fullscreen present parameters made windowed (refresh 0, interval), window styles without border.
- **Smoke test (Windows):** `./build.sh && sh tests/display/smoke.sh` loads `build/sbm_display.asi` into a test program the way DXWrapper does (`LoadLibrary` + `InitializeASI`), makes window calls and a `CDS_TEST` display change (nothing changes on screen), drives a fake `IDirectDraw7` and surface through the hooked vtable entries, and checks the originals were called and the log lines. Four runs since phase 3a: `[Display] Mode` left out (borderless, the default), `windowed`, `Exclusive` (nothing changed: the 640x480 request passes) and an unknown value (borderless, logged); a test-only `[Smoke] Run` key tells the test program which run it is. Borderless (phase 1a): a 640x480 `SetDisplayMode` reaches the fake as the target size, `GetDisplayMode`/`GetSurfaceDesc` report 640x480, the primary's `Lock` lands in the private surface, each `Unlock` makes one stretch into the 4:3 rectangle (one black fill first), and releasing the primary releases the private surface. Logo screen: a 640x480 `StretchBlt` from the program to a larger window is redrawn 4:3, the overlay window opens, the next `Flip`s write the logo into a fake 32-bit back buffer, the overlay closes after 3 of them, the game's frames take over after 6, and once the overlay's close is handled the next `Flip` frees our copies of the logo. Phase 1b: a fake `IDirect3D9` gets a fullscreen `CreateDevice` as windowed with the window borderless and covering its monitor, a windowed request untouched, a refusal retried exactly as asked, and the device's `Reset` made windowed too. `[Display] Monitor` (2026-12-13, LAUNCHER_PLAN E5): run 3 (borderless) writes the main monitor's name before loading the module and gives the fake `IDirect3D9` two adapters with that monitor on adapter 1: the device must be made on adapter 1 (`monitor: CreateDevice adapter 0 -> 1`); run 4 (exclusive, no `DisplayLog`): adapter 1 at the asked 144 Hz, the device and window untouched, no log folder, and when adapter 1 refuses: 1 at 0 Hz, then adapter 0 at 144 Hz. Run 3 also moves the window like the exe's logo (kept over the monitor), puts the pointer at (7,9) from the fake exe and reads it back as (7,9) (the read-and-put-back round trip), and asks for a display change, which must be held (`([Display] Monitor: no display change in this mode)`); the held lines name the device (`(no device: the main monitor)`). The offline test checks the name matching (`dc_mon_norm`, `dc_mon_eq`). Prints `display smoke: ALL PASSED`. Takes about 11 s (it waits for one count dump).

## Session checklist: display module phase 0 (logging only)

Test folder: `scripts\sbm_display.asi`, `dxwrapper.ini` `LoadPlugins = 1`, `SoulbringerModern.ini` `[Debug] DisplayLog=1`. Start from the launcher, let the first intro video play a few seconds, skip the next with Escape, reach the main menu, load a save, quit. Then read `SoulbringerModern\logs\<start>_SoulbringeVCnoeax_<pid>_display.log` (with DXWrapper's log of the same run): load order (the start-up lines before the first `DirectDrawCreate`), every `SetDisplayMode` / `ChangeDisplaySettings*` with its caller, `monitor:` changes, GOG's object or DXWrapper's (the vtable's module), and the video's surfaces and `Blt`/`Flip`/`Lock` callers.

## Session checklist: display module phase 1a (FMV without a mode switch)

Test folder as for phase 0, plus `SoulbringerModern.ini` `[Debug] FmvNoModeSwitch=1`. Start from the launcher, watch the first intro video for a few seconds, press F11 once during it (screenshot of a scaled frame), skip the next with Escape, reach the main menu, load a save, play a minute, quit. Pass:
- the display log's watcher shows **no `monitor:` change** from start to quit (and the screen never goes to 640x480);
- `fmv: 640x480x16 emulated on ...; DXWrapper asked for 3840x2160x16 -> 00000000`, `fmv: frame 1..5 presented ... in N us` and `fmv: video primary released: N video frames presented, 0 failed, ... us on average`;
- the video is 4:3 in the middle with black bars, not stretched to 16:9, not in a corner; note whether the F11 shot looks blocky (nearest-pixel) or smooth;
- Escape skips; the menu, the game, the HUD mouse, 60 FPS and v-sync as before;
- with `FmvNoModeSwitch=0` everything is as in phase 0.

## Session checklist: display module phase 1b (borderless)

Same folder and settings (`FmvNoModeSwitch=1` turns on 1a and 1b). Start from the launcher, watch the first video, skip the next with Escape, reach the menu, alt-tab out and back, load a save, play a minute, alt-tab out and back, quit. Pass:
- the display log has `borderless: CreateDevice adapter 0 [3840x2160 ... windowed 0 ...]: fullscreen -> windowed on monitor (...) -> 00000000` for the video's device and the game's, no `refused` line, and at exit `borderless: N device(s) made windowed, 0 refused`;
- no `monitor:` change, and no black flash between the video and the menu;
- alt-tab leaves and comes back cleanly in the menu and in play (no black screen, no lost textures), and the mouse stays on the game's monitor while the game is in front;
- 60 FPS, v-sync, smoothness and the HUD mouse as before.
- the logo screen after the videos fills the 4:3 rectangle (not the top left corner) and stays until the main menu appears; the log has `logo: StretchBlt ... redrawn ...`, `logo: overlay ... over the game window`, `logo: overlay kept above the new device ...`, `logo: now drawn into the game's own frames ...`, `logo: overlay closed (the same logo is in the game's frames under it)` and `logo: the game's frames take over (first drawn frame, pixel ...)` (a 60 s line means the menu never showed through it), then `logo: our copies of the logo freed (about N KB)` and at exit `logo shown, released and freed`; one brief flicker at the change to the menu is known and accepted (user, 2026-12-04) from logo to menu.

## Session checklist: display module phase 2a (a look at a lower launcher resolution; no new build)

Test folder as for phase 1b (`FmvNoModeSwitch=1`, `DisplayLog=1`). In the game's launcher set the resolution to **1920 x 1080** (the monitor is 3840 x 2160). Play the intros (skip one with Escape), the logo, the main menu, load a save, move the mouse over the HUD and the world, quit. The monitor probably switches to 1080p at the menu: expected, 2b removes it. Then:
- the display log shows the renderer's `SetDisplayMode 1920x1080`, DXWrapper's `ChangeDisplaySettingsExA` (if any, with its caller) and window calls, and the `borderless: CreateDevice ... [1920x1080 ...]` line;
- note how the menu and the game look (whole monitor, a corner, stretched) and whether the cursor matches what is under it;
- `data\devopt.ini`'s numbers (the start-up line) compared with the 1b runs (`1, 27, 0, 1, 1` at 3840 x 2160);
- set the launcher back to 3840 x 2160 afterwards.


Run 2026-12-04 20:45 (process 26848): no monitor switch, but the menu and game in the top left quarter (1a took the renderer's 1080p for a video mode); `devopt.ini` unchanged. Results in DISPLAY_MODE_PLAN 6.8.

## Session checklist: display module phase 2b (borderless below native)

Test folder as for 2a (`FmvNoModeSwitch=1`, `DisplayLog=1`; module SHA-1 `6193f276632b`). Launcher at **1920 x 1080**. Play the intros (skip one with Escape), the logo, the main menu, load a save, move the mouse over the HUD and the world, alt-tab out and back in play, quit. Then set the launcher back to 3840 x 2160 and start once more to the menu (native must look as before). Pass:
- the monitor never changes mode (no `monitor:` line in the display log);
- `below native: the renderer ... asks for 1920x1080x32 on the 3840x2160 monitor`, then `ChangeDisplaySettingsExA 1920x1080x32 ... held: answered done` (DXWrapper's, from `dxwrapper.dll+181633`), and the `borderless: CreateDevice ... [1920x1080 ...]` line (the back buffer at the launcher's size);
- `below native: SetWindowPos ... kept over the monitor` for DXWrapper's window calls (if any), and at exit `below native: used; N display change(s) held, ...`;
- the menu and the game fill the whole monitor (softer than native: 1080p stretched 2x), not a corner, not offset; the HUD and text in place;
- the cursor matches what is under it in the menu and in play (HUD buttons, world);
- 60 FPS and v-sync as before; alt-tab comes back cleanly;
- at native (second start): no `below native` line except the exit summary's `not used`, everything as in 1b.

Runs 2026-12-04 21:00, 21:02, 21:18 at 1920 x 1080: pass (user: looked pretty good, alt-tab fine, cursor lined up). `0 present(s)` at exit: the bars for another aspect need another hook. Native start 21:27 (process 27576): pass, as in 1b.

## Session checklist: display module phase 2c (windowed)

Test folder: `SoulbringerModern.ini` `FmvNoModeSwitch=1`, `DisplayLog=1`, **`DisplayMode=1`** (module SHA-1 `afbbcfd57111`). First start (no `SoulbringerModern\window_size.txt` yet), launcher at **1920 x 1080**: intros (skip one with Escape), logo, main menu, load a save, play a minute, move the window by its title bar, alt-tab out and back, minimise and restore, quit. Second start, same launcher setting: the videos should now play in a window the size of the game's. Then (optional) once with the launcher at 3840 x 2160: the window scaled down to fit above the taskbar. Pass:
- no `monitor:` change; display log: `windowed: DisplayMode 1; window ... client WxH`, `fmv: 640x480x16 emulated ...; DXWrapper asked for <client size>`, `windowed: CreateDevice ... in a window at ...` for the video and the game, `windowed: the renderer ... asks for 1920x1080x32 ...` (first start `saved`, second `unchanged`), DXWrapper's display change `held`, its window calls `kept at the window's place`;
- a normal window with a title bar, no maximise button, not resizable, centred; the videos 4:3 in it, the logo in it, the menu and game filling its client area;
- the cursor (since build `78f0fb28d1ee`: locked in the window while the game is in front): the game's cursor follows the mouse, it cannot leave the window's picture, alt-tab or the Windows key frees it; the log's `windowed: cursor locked ...` / `freed` lines and `SetCursorPos ... mapped to`;
- the videos 4:3 with black bars and the logo shown until the menu, also with `window_size.txt` at 3840x2160 (a window scaled down to fit);
- moving, alt-tab, minimise and restore work; 60 FPS and v-sync as before.

Second runs 2026-12-04 21:54-21:59: video and logo right; the window jumped during the videos and logo, the title bar's buttons out of reach. Fixed (SHA-1 `cb9765784e91`). Third run, pass:
- the window stays at its place (title bar visible) through the videos, the logo and the menu; the log has `windowed: window procedure of ... wrapped` and `a move of the game window ... put back at` lines during the videos;
- drag the window by its title bar: it stays where dropped (`the player moved the window to ...: kept there`), also when the next screen starts;
- alt-tab out, click the title bar to come back: the cursor is free (`cursor free until a click in the game picture`), the minimise button works; click into the picture: locked again (`locked again (a click in the game picture ...)`).

Third run 2026-12-04 22:15: window place and the lock after a click work; the Windows pointer was invisible over the title bar. Fixed (SHA-1 `c53bff7671ed`). Fourth run, pass: the pointer (an arrow) is visible over the title bar and its buttons, after the Windows key or alt-tab; minimise and close can be clicked; back over the picture only the game's own cursor shows; log `windowed: the Windows pointer shown over the window's frame`.

Fourth run 2026-12-04 22:24: minimise works, but the window was restored on the second monitor. Fixed (SHA-1 `c179b7306432`). Fifth run, pass: minimise, then restore from the taskbar: the window comes back on the same monitor at the same place (also after dragging it); the log has no `put back at` with negative coordinates of the other monitor.

Fifth runs 2026-12-04 22:28 and 22:29: pass (restore on the main monitor, close button). Drag run 22:32: the window snapped to the screen's corner while dragged. Fixed (SHA-1 `bcbb8bf82050`). Next drag run, pass: the window follows the mouse smoothly and stays where dropped (`the player moved the window to x,y`, not -3,-37), also when the next screen starts; `during the player's drag ... given back` lines show DXWrapper's snaps undone.

Runs 22:37-22:39: drag passed; the videos played at the previous start's size after a launcher change. Fixed by learning the launcher's choice (SHA-1 `f0353510b72d`; `window_modes.txt` seeded with 24/30/39). Next run, pass: set the launcher to 1680x1050: the videos already play in a 1680x1050 window (log `the launcher's choice (Device 13, GraphicsMode 30) is 1680x1050 (learned before)`), no resize at the menu; then a resolution not used before (e.g. 1920x1080): that start uses the remembered size, logs `not seen before` and `learned: ...`; the next start at that resolution plays the videos at it.

Learning run 22:49-22:50: pass.

## Session checklist: display module phase 2d (exclusive fullscreen) — superseded

**Superseded (user, 2026-12-04):** exclusive fullscreen is DXWrapper's alone; `DisplayMode=2` now leaves everything to DXWrapper (the module only logs), so the videos switch the monitor in that mode. The checklist below is kept as the record of the 2d build.

Test folder: `FmvNoModeSwitch=1`, `DisplayLog=1`, **`DisplayMode=2`** (module SHA-1 `9602d2517487`). Launcher at **1920 x 1080** first, then at **3840 x 2160**. Intros (skip one with Escape, let one play), logo, main menu, load a save, play a minute, alt-tab out and back in the menu and in play, quit. Pass:
- at 3840 x 2160: no `monitor:` change at all; at 1920 x 1080: exactly one, when the menu starts (`exclusive: the renderer ... asks for 1920x1080x32 ...: the monitor switches to it once`), none during the videos;
- the videos 4:3 with black bars, Escape skips; the logo shown 4:3 (check whether it shows before the menu: there is no overlay window in this mode);
- the menu and game fill the screen; the cursor matches; 60 FPS and v-sync as before;
- alt-tab: the desktop comes back at its own mode, and the game at its mode when you return (DXWrapper's `Reset`);
- the exit line `exclusive: N device(s) left exclusive fullscreen; ...`.

**Results (2026-12-04 23:04-23:10, 3840x2160 only):** videos, logo, menu and game fine, no monitor switch. The first alt-tab and return work; **the second return ends the game** (KNOWN_CRASHES #3, 2 of 2, also with DXWrapper's DirectInput 8 keys off). Still to run: 1920x1080, and alt-tab again once #3 has a fix.

**#3 without our module (set up 2026-12-04):** `FmvNoModeSwitch=0` (module logs only), launcher 3840x2160: past the menu into the game, alt-tab out and back twice. The videos switch the monitor to 640x480 in this run (expected). Report whether the second return ends the game.

## Session checklist: display module phase 3a (the `[Display] Mode` setting)

Since phase 3a the test switches are gone (older checklists above name them): `FmvNoModeSwitch=1` + `DisplayMode=0/1` is now `[Display] Mode=borderless/windowed`, and `DisplayMode=2` is `Mode=exclusive` (DXWrapper alone). Test folder: `Mode=borderless`, `[Debug] DisplayLog=1` (module SHA-1 `82e682f08278`).
- `Mode=borderless`: as the 2b runs (no monitor switch, videos 4:3, alt-tab fine); the display log's first line says `display ours`, then `borderless: Mode=borderless`;
- `Mode=windowed`: as the 2c runs (`windowed: Mode=windowed; window ...`);
- `Mode=exclusive`: DXWrapper alone (the monitor switches for the videos); the log says `display DXWrapper's alone` and `exclusive: Mode=exclusive: ...`;
- `Mode` deleted from the ini: borderless.

## Session checklist: display module phase 3b (shipped, installer)

Offline (2026-12-04): a test package built into `build/release_test/` (the published beta.4 zip untouched) and its `install.bat` run in scratch game folders: fresh install (`dxwrapper.ini` with `LoadPlugins = 1`, `scripts\sbm_display.asi`); an upgrade over beta.4 (our marker, `LoadPlugins = 0` -> 1, no other byte changed); a player's own DXWrapper and `dxwrapper.ini` (left alone, a NOTE printed, the file unchanged); `uninstall.bat` (module and empty `scripts\` removed, `dxwrapper.ini` kept); a second install (nothing more to change). In game: the next release candidate installed by its own `install.bat` into a clean copy of the game, then a run in each `[Display] Mode`.

## Launcher (`SoulbringerModern.exe`, LAUNCHER_PLAN step E)

- **Offline:** `tests/launcher/test_launcher_core.c` (plain C core `src/launcher/launcher_core.inc`): in-place ini edits (a value replaced with spaces and line endings kept, a key added after its section's last key line, LF files stay LF, a new section, comments and other sections untouched), `LauncherConfig.ini` exactly as GOG's `patch.dll` writes it (72 bytes for 13/39), and with `dist/SoulbringerModern.ini` every `[Display] Mode` set and set back byte for byte. Phase 2's settings tabs (`launcher_rows.inc`): 7 tabs from the settings table, no `[Display] Mode`, no empty headings, the `[Text]` tree, slider positions and value text; every row of `dist/SoulbringerModern.ini` and `third_party/dxwrapper/dxwrapper.ini` (second argument) reads the table's default, and every value set and set back gives the file byte for byte.
- **Smoke test (Windows):** `./build.sh && sh tests/launcher/smoke.sh`: the offline test, the exe's imports equal `tests/launcher/imports.txt` (a new import fails, plan 6.7; update the list on purpose), and `--write-config` in a scratch game folder with a scratch `APPDATA` (never the real one): `LauncherConfig.ini` byte-exact with `EAX=0` and a backup once, `data\devopt.ini` created (20 bytes), `SoulbringerModern.ini` unchanged when nothing changed, a `[Display] Monitor` kept; with `tests/data/launcher_devices_2026-12-12.txt` as `devices.txt`: `Device` moved to 13 (T&L of a real driver), the last start's size kept as its index, `LauncherConfig.ini` created when missing. The offline test also parses that file (device pick, sizes, aspect labels). Prints `ALL PASSED`. `--detect` with stand-in renderers (`tests/launcher/detect_stub.c`, built as Sft8Lib.dll in `data\` and D3d6Lib/D3d7Lib.dll in `data\Stealth\Render\`): each `Detect` checks the list as the game prepares it, the exit code must be 19 (1 + 10 + 8 records; 1000 or more = a wrongly prepared list).

## Unreleased UI checks (2026-12-21)

`compass_dialog_tests` covers rotated compass placement, complete Options groups, dialog overlap, all five value offsets, press movement and SharpCursor on pages 82-84 at 100% and 300% over gameplay and a dialog. `SC` toggles the cursor in replay and `CSZ` sets its size. `wide_inventory_test` checks compass placement on wide bars. The harness checks submitted geometry and UVs. Verify actual filtering, visibility and animation in game. At 300% each opaque cursor texel should occupy a uniform 3 x 3 block. See [capture results](../docs/DEVLOG.md) and [next checks](../docs/OPTIONS_SCREEN_SHARPNESS.md#world-captures).

## World frame logging (manual, after an authorized build)

Compare Log=0, Log=1 with FrameCapture=0, and a marked capture with both enabled. Only the last should produce world diagnostics. Check the same scene before, during and after a capture for unchanged rendering. Follow [world comparisons](../docs/OPTIONS_SCREEN_SHARPNESS.md#reading-world-diagnostics). Verify nonzero validated parents, reverse commits matched to their Add rows, screen bounds on the right actor, successful min/mag/mip queries, and no dropped samples. Repeat captures to check resets. Verify original calls after EndScene and explicit unload. Replay alone cannot validate the live device or x86 stack.

## SharpPlayer and SharpNPCs

After an authorized build, compare a stationary player and NPC together at normal and maximum zoom. Check both off, each alone, both on, then both off again via F10. Repeat with Log=0 and with frame capture. For eligible sorted entries expect mag=1 only for enabled groups and min=2 throughout. Subtract one from sortedMat to compare with the submitted material. Check neighboring draws, movement particles, transparency, foreground occlusion, equipment changes, other NPCs and Stock. Confirm capture completion leaves enabled switches working and explicit unload restores both calls.

## SharpMovementTrail (manual after an authorized build)

Compare off and on at a fixed camera. Click a fresh destination each time. Include isolated room sparkles, a concurrent spell, snow, a short click and repeated distant clicks. Check only the path changes, including behind foreground objects. Verify matched and sharpQuads are positive during movement, restoredRuns is positive and errors and pending are zero. Dual passes may double sharpQuads. Check idle captures after the path fades have zero matches. Repeat with Log=0, SharpCursor and character options changed independently, Stock, toggling off mid-path and explicit unload.

For the revised matcher, use session 32624 frames 1 and 2 as directional examples and 16700 frames 1 through 9 as negative controls. Check candidates separately from matched and sharpQuads. Verify overlapping unselected particles retain linear filtering and no game particle callbacks change.

## TextureEdges (manual after an authorized build)

Look at the opening scene's bridge ropes with TextureEdges=0 and 1: the thin grey line along the ropes' top edges should go with 1. Toggle it through F10 and give materials a moment to change; the renderer sends the address mode only when a material's bits change. With Log=1 expect `texture edges: on` and, after switching off, `texture edges: off`. Walk a few areas looking for textures that should have repeated (stretched last row or column instead). Check Stock and unload.

## HUD fade (`[Interface] HudOpacity`, `HudFadeTime`, replay test "hud fade")

The replay test covers hiding (`HudFadeTest=0`), the timed fade, see-through copies in the late pass (harness `RL`), the depth pre-pass for overlapping layers (harness `RP` = the pass before the late one, `HL` = `[Debug] HudFadeLayers`, `HZ` = the device's depth test as the DLL reads it, `HA` lines end in the quad's z), the delay and fade scaled by `HudFadeTime` (harness `HTM`), solid in combat (gauge fills in the frame: the enemy's gauge, health or mana going down; one frame late) and at low health (health fill below 30 % of full). In game: at `HudFade=50` the compass on its orb as see-through as the rest (`HudFadeLayers=0` for comparison, read at start); with `Log=1` one `hud fade: device state before the pre-pass` line and `hud fade: combat ...` lines in a fight.
