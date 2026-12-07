# Widescreen HUD: plan

**Status (2026-12-06): building, on branch `widescreen-hud`** (user: kept off `main` until it works). Phase 0 done (section 3.6), phase 1 (art) done, phase 2 built and play-tested (2026-12-06, `[Interface] Hud=extended`). The user's idea.

## 1. Goal

A HUD made for 16:9, built on the layout the user plays with, `[Interface] Hud=right` (the whole HUD at its 4:3 proportions in the bottom-right corner, the column at the right edge standing on the bar's right end): **the bottom bar is extended to the left, to the screen's left edge**, so it runs the full width of a 16:9 screen with its proportions intact, instead of ending with the world showing to its left. The extra length is new pixel art that extends the game's own (pipe rails, frames), redrawn or extended by the user. **It ships with Soulbringer Modern** (user's decision, 2026-12-06, section 7).

Target: 3840x2160 (16:9) first, like the rest of the mod (CLAUDE.md "Agreed order"). Other aspects (16:10, ultrawide) come later and may need a different piece count.

## 2. The game's HUD today

**Texture pages** (`data\`, 256x256, 16-bit A1R5G5B5: each texel fully transparent or fully opaque; `TPAGE73-77.BIN` are 8-bit copies; hashes in `dist/textures_interface.txt`):

| Page | Contents |
|---|---|
| `tpage73.b16` | the right action column: pipe frame, the ‹ › selector box, the six action icons, the slot rows |
| `tpage75.b16` | a near-identical second copy of the column |
| `tpage74.b16` | the bottom bar: three horizontal strips with the gold pipes, the large orbs and the portrait orb |
| `tpage76.b16` | the same bar strips with the red, blue and purple gauge fills inside |
| `tpage77.b16` | the gauge bars (red, blue), a small dark panel, five bulbs (dark to lit) |

**How it is drawn** (RENDERER_API "Drawing model", `src/ui_layout.inc`): the game designs on a 640x480 canvas and stretches it to the screen. The bar is drawn by caller `0x4B686A` as tiles at canvas y 420-480, each 150-300 units wide (`g_fBar`); the column as tiles at x 536.667-640 above y 421 (`g_fCol`); ornaments, bulbs and orbs by the sprite caller `0x4A9195`; text and the 3D icons on top. In the original 4:3 picture the column stands on the right end of the bar. The proxy already re-places every one of these quads each frame (`ui_how`, `ui_place`): `split` puts the bar bottom-centre at 4:3 proportions and the column at the right edge.

**Mouse and clicks:** the game keeps its HUD where it designed it; `HudMouse` (`ui_hud_mouse`, `ui_hud_aim`, `ui_hud_dead`) maps the real mouse to the game's position of the part under it. A longer bar must stay inside that mapping (section 4).

## 3. Design

**3.1 The shape** (user, 2026-12-06; reference screenshot `SBM_4272_001.bmp`, 3840x2160, `Hud=right`, original textures (`[Textures] Interface=0`), `MaxAspect=0`; also `SBM_10244_001.bmp`, `Hud=center`, original textures: bar at x 480-3360; the first reference `SBM_10060_001.bmp` had the HD pack's interface textures). Today the bar spans x 960-3840, y 1890-2160 (canvas y 420-480 at 4.5 px per unit) and is drawn as three tiles of 960 px, the three strips of `tpage74` (each a third of the 4:3 bar). Its left end is a plain cut through a ribbed block (no end cap) at x 960, followed by the compass orb, the item orb and the health/mana gauges; its right end is the same ribbed block at the screen edge, under the column. The column (x 3328-3840, above y 1890) and everything interactive stay exactly where they are. **The extension fills x 0-960, y 1890-2160 at 4K: exactly one more tile of the bar's own size (960 x 270 px; canvas 213.33 x 60; one strip of `tpage74` is the same size in the page).** So the art is one extra strip in the game's own format, drawn left of the game's left strip. Its right edge must meet the ribbed block at x 960 (or replace that cut with a proper join); its left edge meets the screen edge, like the bar's right end. Possible content: the twisted top and bottom rails continued, empty frames like the gauge housings, an end piece at the screen edge; the user decides. Other aspects: the width left of the bar is `W - 4/3 H` (16:10: 1/12 of the width less), so the strip is cut on its left at narrower screens, never stretched; wider than 16:9 would need it repeated (not a focus).

**3.1a Buttons at the far left** (user, 2026-12-06, after mockup A): the compass and inventory buttons go to the screen's left edge. The bar's left part (ribbed end block, compass orb, inventory orb, the pipe joint after it: x 960-1670 at 4K, the first 710 px of the bar's left tile) moves to x 0-710; **the new strip goes between it and the gauges (x 710-1670)**, so both ends of the strip are joins to the game's art and the bar's left end at the screen edge is the game's own. The gauges, centre orb, portrait, big orb and column stay where `Hud=right` has them. In the mod this means: the bar's left tile is cut in two at the joint/gauge boundary (vertex x and UV clipped, as the same quad drawn twice), the compass and inventory sprites (and anything drawn on them: the compass needle, highlights) moved by -960 px (at 4K; `W - 4/3 H` in general), and `HudMouse` (`ui_hud_aim`) given the moved part so their clicks and tooltips follow. Mockup B (private, `HUD_textures_private\mockups\`): pieces of the game's own bar only, compass top cut out with the centred screenshot as a mask.

**3.1b The layout the user chose** (user's notes on mockup B, 2026-12-06; mockup C, private): no empty frames: after the compass and inventory the bar goes straight into the **player's health/mana gauges**, which are **extended**; the **enemy's gauges** are extended **to the same length**; the **centre orb (the button between them) is centred** between the two. At 4K: compass, inventory and joint x 0-710, joint 710-760, player gauges 760-1792 (1032 px), centre orb section 1792-2052 (its centre at x 1922, the screen's centre within 2 px), enemy gauges 2052-3089 (1037 px), joint, then the portrait, big orb and column where `Hud=right` has them. The gauge frames' rails repeat every ~144 px at 4K (about 38 texels of the page), so the frames can be lengthened by repeating a rail section. **This changes what the mod must do:** the extra length is no longer a strip beside the bar but a lengthening of the two gauge frames, and the game's own health, mana and enemy gauge fills (drawn by the game at their length, proportional to the values) must be stretched or re-scaled to the longer frames, so a full bar still fills the frame; the centre orb (and anything on it) moves to the middle, the gauges' click and tooltip areas follow (`HudMouse`). New art needed: perhaps none, if repeated rail sections join cleanly in the game's own pages (to check in Phase 0 at page scale); otherwise only clean repeat pieces for the frames.

**3.1c Seamless frames** (user's notes on mockup C, 2026-12-06: the doubled pipe joints and the repeating shading in the bars showed; mockup D, private). Each lengthened gauge frame is built by row group: the **rails** (top and bottom rope) and the **tab row** between the two gauges repeat their own section (147 px at 4K: a rope segment with its gap; one tab with its spacing) and take the remainder from a plain stretch (45 px = three rope twists of 15 px, from inside a rope segment; from between two tabs); **everything else** (the fills with their shading, the frame's inner lines) keeps the frame's end caps (40 px) and is **stretched** smoothly in between, so no shading repeats. No extra joints: one joint after the inventory, one before the portrait; the bar's left end block runs a few pixels off the screen edge instead. In the mod: the game's gauge fills are separate quads (`tpage76`/`77`) and would be stretched, which matches this; the frame tiles would be drawn as several quads (end caps, repeated rail/tab sections, stretched middle) instead of one.

**3.1d Long pipes at the joints** (user, 2026-12-06: mockup C is the base going forward; mockup E, private). The pipe joint between the inventory orb and the player gauges, and the one between the enemy gauges and the portrait, are one long pipe each instead of a row of repeated rings. Each joint is the game's pipe piece (a flat ring, then a ring with a shading gradient) twice; the flat ring next to the orb now runs all the way to the shaded ring, so each joint is one long flat pipe with one shaded end next to the gauge frame (mockup F, confirmed by the user on a small proposal first; mockup E, which stretched the whole joint, was a misreading). Upper and lower pipe; the rails above and below stay as they are. Mockup D's other changes (stretched gauge fills, rails and tabs repeated at their own spacing) are not in mockup F; which of them to keep is the user's call.

**3.1e The prototype: the chosen art** (user, 2026-12-06: "we can use the files in the prototype folder for the implementation"). Mockup F rebuilt at page scale from the original `data\tpage74.b16` texels only (private: **`HUD_textures_private\Prototype V4\`**, the current version, user 2026-12-06: V3 plus the `tpage77` strips; `Prototype V3\` (smooth frame lines), `Prototype V2\` (after the joint rebuild) and `prototype\` (earlier versions) are kept):
- `widescreen_bar_1024x80.png`: the **whole new bar**, 1024 x 80 texels, 1 px = 1 texel (1024 texels = 3840 px at 4K, 3.75 px per texel across and 4.21875 down, measured on `SBM_4272_001` 2026-12-06: the canvas's 4.5 px per unit with 256 texels = 213.33 units across and 240 down; the bar's row 80 is the screen's bottom edge, so it covers y 1822.5-2160; rows 0-16 are the orb tops, the bar body is rows 17-79), 1-bit alpha. `tpage_wide_A.b16` / `tpage_wide_B.b16`: the same in the game's page format (256x256 A1R5G5B5, raw, 131072 bytes), laid out like `tpage74` (page A rows 176-255 / 80-159 / 0-79 = bar columns 0-255 / 256-511 / 512-767; page B rows 0-79 = columns 768-1023). `hud_b16_tool.py` converts PNG <-> `.b16` both ways (exact round trip; also exact on the original `tpage74`).
- Columns: 0-172 original left end, compass, inventory; 173-198 left joint (long flat pipe 174-190, shaded ring 192-197); 199-477 player gauge frame (278 texels; original 161, plus three repeats of a 39-texel rail period); 477-546 centre orb, its centre on column 512 (the screen centre); 546-824 enemy gauge frame (278 texels); 825-850 right joint (exact mirror of the left: shaded ring 826-831, long flat pipe 833-849); 851-1023 original portrait orb, big orb, right end.
- **Joints** (rebuilt 2026-12-06 after the user saw the right one did not match the left; the first right joint was built one column off): the game's two joints are mirror images, so both are built from the original joint's structure: the flat ring keeps its two edge columns and repeats its plain middle (6 -> 17 texels), the short rope segment over it is lengthened by its own 4-texel twist, everything else (dark lines, shaded ring, gaps, the long rope segment) unchanged. The joints match each other except 2 texels that differ in the original too. Earlier files: `prototype\previous_2026-12-06_1328\`.
- **Every texel is an original `tpage74` texel, only rearranged** (column copies, the two flat rings widened by repeating their own columns); no pixel is new or recoloured. The olive-green shading on the gauge frame lines and the green specks in the rails are the game's own (they are in the original page too); a recolouring pass (`prototype\green_fix\`, private) is not used.
- **`tpage76`** (the same bar with the gauges filled, identical transparency mask; added to Prototype V2 2026-12-06): `widescreen_bar76_1024x80.png`, `tpage76_wide_A.b16` / `_B.b16`, built with the same column map, except the fill rows (28-42, 54-68) inside each gauge, which are stretched (6-texel ends kept, middle 152 -> 269 texels) because the 39-texel repeat left hard seams in the cloudy fills; only original `tpage76` texels. Which page the game's fills come from is checked in phase 0.
- **`tpage77`** (Prototype V4, 2026-12-06, user: the extended gauges need it too): its health and mana strips (rows 0-14 and 17-31, 148 texels) are exact copies of the player's fills in `tpage76`. New strips of 265 texels are cut from the V3 `tpage76` bar (bar cols 206-470), so they line up with the longer gauges: `tpage77_fills_265x32.png` and `tpage77_wide.b16`. 265 texels do not fit a 256-wide page, so each strip is stored in two pieces (texels 0-255 at its own rows, the last 9 at cols 0-8 of rows 34-48 / 51-65) and the mod draws each fill as two quads, cut to the value across both. The rest of `tpage77` (an icon, a black block, the bulbs) stays the game's own.
- **Frame lines** (Prototype V3, 2026-12-06, user's note: a repeating pattern along the lines under the gauges): the thin lines along each gauge (rows 23, 25-27, 44-45, 51-52, 70-72) are one lighting gradient across the gauge in the original; V2 repeated a 39-texel slice of them. V3 stretches them like the fills (6-texel ends kept, 152 -> 269 texels) in both the `tpage74` and the `tpage76` bar. So only the rails and tabs are repeated slices; fills and frame lines are stretched.
- **Final mockup** (2026-12-06, user's request; private, `Prototype V4\final_mockup\`): a full 4K frame from `SBM_4272_001` with the game's bar and column redrawn from the pages only: the V4 bar, the `tpage77` strips (full health and mana; a second version with the enemy gauges from the `tpage76` bar), and the column from the game's `tpage73`/`tpage75`, unchanged and placed as measured above. In that frame the game drew the column's arrows, item icons and the slots with content from `tpage73` and the empty slots from `tpage75` (lit and dim copies), found block by block; the mockup copies that.
- **This replaces the "left strip" idea of 3.1/3.2:** the mod draws this whole bar instead of the game's three bar tiles, rather than adding a strip beside them. Phase 1 (art) is done unless the user retouches the PNG.

**3.6 Phase 0 findings** (2026-12-06, sessions 4272 and 3368, `Hud=right`, original textures, 4K; DEVLOG "widescreen HUD phase 0"). Material = texture slot: `49` `tpage73`, `4A` `tpage74`, `4B` `tpage75`, `4C` `tpage76`, `4D` `tpage77`, `59` `tpage89`. Texels below = slot UV x 256. "Laid out" = where `Hud=right` puts it at 4K today (the bar squeezed 0.75 across: canvas x -> 960 + 4.5 x px).

| # | Piece | Caller, bucket | Slot | Texels (u, v) | Canvas (game) | Laid out at 4K |
|---|---|---|---|---|---|---|
| 1 | Column, top | `4B686A` b0 | 49 | 132-255, 0-255 | 536.667-640, 0-240 | x 3375-3840, y 0-1080 |
| 2 | Column, lower | `4B686A` b0 | 49 | 0-123, 0-191 | 536.667-640, 240-420 | x 3375-3840, y 1080-1890 |
| 3 | Column, dim piece (selector) | `4B686A` b0 | 4B | 140-172, 78-99 | 543.333-570.833, 73.125-93.75 | x 3405-3529, y 329-422 |
| 4 | **Bar, left third** | `4B686A` b0 | 4A | 0-255, **192-255** | 0-213.333, 420-480 | x 960-1920, y 1890-2160 |
| 5 | **Bar, middle third** | `4B686A` b0 | 4A | 0-255, **96-159** | 213.333-426.667, 420-480 | x 1920-2880 |
| 6 | **Bar, right third** | `4B686A` b0 | 4A | 0-255, **16-79** | 426.667-640, 420-480 | x 2880-3840 |
| 7 | **Orb top, left** (compass) | `4A9195` b2 | 4A | 33-93, 177-191 | 27.5-78.333, 405.938-420 | x 1084-1313, y 1827-1890 |
| 8 | **Orb top, right** (portrait) | `4A9195` b2 | 4A | 161-221, 1-15 | 560.833-611.667, 405.938-420 | x 3484-3713, y 1827-1890 |
| 9 | **Compass** (one sprite, same in every frame seen) | `4A9195` b2 | 59 | 12-51, 12-51 | 30.44-76.458, 411.852-473.209 | x 1062-1339, y 1853-2129 (rigid) |
| 10 | **Player health fill** | `4B686A` b0 | 4D | 0-**147 x value**, 0-13 | from 162.667, y 431.333-446.889 | x from 1692, y 1941-2011 |
| 11 | **Player mana fill** | `4B686A` b0 | 4D | 0-147 x value, 17-30 | from 162.667, y 455.778-471.333 | x from 1692, y 2051-2121 |
| 12 | **Enemy health fill** (the enemy's **lower** row; uses the red health strip) | `4B686A` b0 | 4D | 0-147 x value, 0-13 | from 355.167 (full: to 477.333), y 455.778-471.333 | x from 2558, y 2051-2121 |
| 13 | **Enemy name** (the enemy's upper row, e.g. "Brigand") | text `42B0BC` b3, 16xY, **in one batch with column labels** | 50 | glyphs | about x 406, y 437 | glyph by glyph (`*G`) |
| 14 | Tooltip box (Compass, Inventory screen, Options screen, Character screen) | `456ABD` b4 | 4D | one texel (250, 1), colour `80808080` | at the cursor | follows the cursor (`BT`) |

What this settles:
- **The bar body is 64 rows** (page rows 192-255 / 96-159 / 16-79); the 16-row orb tops (#7, #8) are separate sprites from the rows above. The prototype's 1024 x 80 bar holds both, so the mod hides #4-#8 and draws the prototype bar's 80 rows itself (rows 0-16 = orb tops, 17-79 = body). The orb tops' texel ranges match the prototype's columns (left orb top at bar cols 33-93, right one at page-B cols 161-221 of the right third).
- **Gauge fills come from `tpage77`, never `tpage76`.** `tpage76` (slot 4C) is loaded but no quad used it in either session. Each fill is one quad whose width and right UV both scale with the value (full = 147 texels; e.g. health 118/147 drawn 0-118). So the V4 `tpage77` strips (265 texels) match exactly how the game draws; the `tpage76` wide bar is not needed for drawing (kept with the art).
- **The enemy has one gauge** (health, in the lower row) and its **name** in the upper row as text. The name sits in a text batch shared with column labels, so it must be moved glyph by glyph (the layout already handles mixed batches).
- **Hover changes no bar art:** hovering the compass, inventory orb, centre orb and portrait only adds a tooltip at the cursor. Clicking the centre orb opens the options screen. No highlight sprites were drawn.
- **Nothing else is drawn on the bar** in these frames (no 3D model in the orbs: the inventory bag and the portrait face are part of the bar's texture).
- **Scales confirmed:** 256 texels = 960 px across (3.75 px per texel), 64 rows = 270 px (4.21875 px per row), orb tops 63 px for 15 rows.
- **Not seen yet** (later in the game): an item in the inventory orb, the right big orb unlocked, an enemy with a second gauge, low mana. Phase 2 logs any unknown quad drawn over the bar (`widehud: unknown` lines) so these show up when the user gets there.

**3.2 Where the new art lives.** The game's pages are full, and the game's draw calls address fixed rectangles of them, so the extension cannot go into the original pages. Instead:

- the proxy creates **texture slots of its own** for the extension pieces (as the EAX notice does with slot `0xF0`: created inside the game's texture creation, written with `fpg_write_pixels`, recreated after `DestroyAllTextures`), at the HD size if an HD pack is in use (4x: 1024x1024), else 1x or 2x;
- at each gameplay frame with the bar on screen (`g_fBar`), it **drops the game's three bar tiles and draws the prototype bar (3.1e) itself** (`ui_draw_quad`, four 256-wide quads from the two slots) in the bar's bucket, and moves with `MaxAspect`, the fade (HUD_FADE_PLAN) and Stock (off). (Earlier idea, superseded by 3.1e: a left strip drawn beside the game's tiles.)
- what the game draws **on** the bar follows its orb: compass needle and highlights, the inventory item, the centre orb's states, the portrait; the **gauge fills** (`tpage76`/`77`) are stretched from 161 to 278 texels so a full gauge still fills its frame; `HudMouse` click and tooltip areas move with them;
- the gauge fills (tpage76/77) and anything animated stay the game's; the extension is static art (pipes, end caps, perhaps a decorative orb).

**3.3 The art.** *(Superseded by the prototype, 3.1e.)* The user draws the pieces, extended from the game's own pipes (section 5). A piece list (left run, right run, two end caps, joins to the game's bar ends, the join under the column) is fixed in Phase 0 from the game's actual UV rectangles, so the joins line up pixel for pixel.

**3.4 How the art is stored and shipped** (decision in section 7):
- **(a) Finished art in the zip** (`SoulbringerModern\hud\wide_*.png` or a raw 16/32-bit format the DLL reads without a C runtime): simplest; ships pixels derived from the game's.
- **(b) Only the new pixels in the zip**, combined at runtime with the player's own `tpage74/76.b16`: the shipped files hold the user's drawn parts plus a list of rectangles copied from the game's pages when the game uploads them. Ships the least game-derived content; more code. **With the prototype (3.1e) there are no new pixels at all:** the bar is a column map of `tpage74` (which source column goes to each of the 1024 columns, with the two widened rings as repeated columns), so (b) ships only that map, built in the DLL when the game uploads `tpage74`; any texels the user retouches later would ship as a small patch list.
- **(c) HD version** for players with the HD pack: a 4x version of the user's own strip (drawn or upscaled by the user), **never drawn from the HD pack's pages**: that pack is another author's work (HelloKittyDeathMachine, Nexus Mods), so art derived from it cannot ship without their permission. Decided after (a)/(b).

**3.3a Source art: the original textures** (user's question, 2026-12-06; decided: originals). The strip is drawn from the game's own pages (`tpage74`/`76`, 256x256 1x, `HUD_textures_private\original_1x\` and `original_4x_pixels\`), at the game's page scale (a 256-wide strip, 1-bit transparency), because: (1) it matches what every player has, with or without an HD pack; (2) the joins are checked against exact original pixels; (3) the HD pack is a third party's upscale and must not be the source of shipped art; (4) the mod's ship decision covers art derived from the game, not from other mods. Reference screenshots for the joins are taken with `[Textures] Interface=0`. An HD player would see a 1x strip next to an HD bar (softer); (c) addresses that later.

**3.5 Setting.** Built as a layout value, **`[Interface] Hud=extended`** (user, 2026-12-06: "a native 16:9 HUD"; first a `WideBar=1` switch, then `Hud=wide`, both never released): `right` with the bar extended to the left edge, `right` below 16:9; with `split`/`center` the bar is centred, so an extension would need pieces on both sides (later, if wanted). Off with `Stock`, `Layout=0`, `Hud=stretched`. In the shipped ini, `SETTINGS.txt`, README.

## 4. Things to keep working

- **Clicks:** the compass, inventory, centre orb and gauges move (3.1e), so their click and tooltip areas move with them (`HudMouse`, `ui_hud_aim`); the rest of the longer bar counts as HUD, so no world clicks go through it: today the area beside the 4:3 bar is world (`ui_hud_dead` keeps the game's cursor out of its own HUD there), and `ui_hud_dead` already treats the bar's line as HUD.
- **What the extension covers:** the world strip beside the bar becomes HUD; with the HUD fade (HUD_FADE_PLAN) it fades with the bar. The right column is not changed (user).
- **Tooltips, messages, combat numbers** drawn over the bar's area keep their places (the quest message is centred over the bar).
- **Aspect cap** (`MaxAspect`): the bar extends to the capped edges, not the screen's.
- **Resolutions:** sized from the screen like everything else; 16:10 and narrower need a shorter bar (shorter gauges; the 1024-texel bar fits 16:9 exactly), wider than 16:9 is not a focus.
- **Layout=0, Stock, `Hud=stretched`:** the game's own HUD, no extension.

## 5. Making the art

*(Superseded by the prototype, 3.1e: no pieces are drawn; kept for the record.)*

- **Source:** the five pages above (and their HD versions). A tool (`tools/hud_pages.py`, Phase 0) exports them to PNG with transparency, and the bar's actual pieces as the game draws them (from a frame capture's UV rectangles) to a layout sheet at 1x and 4x, with guides where the joins are.
- **Drawing:** the user extends the pipes and end caps in any editor that keeps 1-bit transparency at 1x (or full alpha at 4x); the tool checks the joins against the game's pixels and converts the result into the shipped format.
- **Preview:** a replay-harness mode or a small tool composes the full 16:9 bar (game pieces + new art) into a PNG before any game build.

## 6. Phases

| Phase | What | Exit check | Status |
|---|---|---|---|
| 0 | **Map the bar**: from a gameplay frame capture (`FrameCapture=1`, or existing logs if they hold one): every bar/column piece (page, UV rectangle, screen rectangle, draw order); what is drawn on the bar (compass needle and highlights, inventory item, centre orb states, portrait) and the gauge fill quads (`tpage76`/`77`) with how their length follows the values; the `HudMouse` areas; confirm the scales measured on the screenshot (3.75 px per texel across, 4.21875 down; column top piece `tpage73/75` cols 128-255 at x 3360-3840, y 0-1080, lower piece cols 0-127 at x 3375, y 1080-2160) and which column elements come from `tpage73` (lit) or `tpage75` (dim). No game build needed if a capture exists. | A table of the bar's pieces and overlays. | **done 2026-12-06** (section 3.6; sessions 4272 and 3368; later-game states logged in phase 2) |
| 1 | **Art**: the prototype bar (3.1e), from original texels only, with the PNG <-> `.b16` tool and previews (private). | User happy with the preview. | **done** (2026-12-06), unless the user retouches it |
| 2 | **Drawing in game**: own texture slots built from `tpage74` (storage (b): the column map), the game's three bar tiles replaced by the prototype bar with `Hud=right`, overlays and gauge fills moved/stretched, `HudMouse` areas moved, the switch (`WideBar` or a `Hud` value); replay tests (placement at 4K and 1080p, MaxAspect, Stock and Layout=0 untouched, draw order). | Replay ALL PASSED; user's F11 screenshots at 4K. | **done** 2026-12-06 (DEVLOG "phase 2 built" and after; replay passes; play-tested at 4K: colours, gauges, enemy gauge and name, tooltips, clicks, GAME OVER) |
| 3 | **HD version and shipping**: 4x art or pieces from the HD page; packaging (`make_release.sh`), installer, README credit and licence note. | Zip checked; user's play test with and without the HD pack. | not started |
| 4 | **Other aspects** (16:10, 1440p, 1080p): piece lengths per aspect. | Deferred resolution pass (ROADMAP "Later"). | not started |

## 7. User's decisions

| Question | Decision |
|---|---|
| Build it? | **yes** (user, 2026-12-06, after the plan), on branch `widescreen-hud` |
| Ship the art with the mod? | **yes** (user, 2026-12-06): it is derivative work and in the mod's scope. **This is an exception to the standing rule "never commit or redistribute game files"**, for this art only, decided by the user; to be noted in README/CHANGELOG with what it is derived from. Recommended: store it as in 3.4 (b), so the zip carries the user's drawn pixels and the game's pixels come from the player's own copy |
| Source art | **the original textures** (user, 2026-12-06; section 3.3a), not the HD pack |
| Storage: (a) finished art / (b) new pixels only / (c) HD | **(b)** (2026-12-06): copy runs from the player's `tpage74`/`tpage77` (`src/wide_hud_map.inc`, numbers only), checked by checksum; (c) later |
| The art | **the prototype bar** in `HUD_textures_private\Prototype V4\` (user, 2026-12-06; section 3.1e); the game's own green shading stays, no recolouring |
| Compass and inventory buttons | **at the far left of the screen** (user, 2026-12-06; section 3.1a, mockup B) |
| Gauges and centre orb | **no empty frames; player and enemy gauges extended to equal lengths; the centre orb centred between them** (user's notes on mockup B, 2026-12-06; section 3.1b, mockup C) |
| Which layout | **`Hud=right`, bar extended to the left** (user, 2026-12-06; reference screenshot `SBM_10060_001.bmp`) |
| Setting name (`WideBar=1` or a new `Hud` value) | **`[Interface] Hud=extended`**, described as a native 16:9 HUD (user, 2026-12-06; first built as `WideBar=1`, never released); falls back to `right` below 16:9 |
| Column: keep at the right edge on the bar's end | yes: unchanged (the `right` layout already does this) |
| Default on or off | off until play-tested |

## 8. Risks

- **Joins:** the game draws its bar ends with bilinear filtering; our pieces must match colour and edge at every scale (1x/4x, with and without the HD pack, compressed DXT1 or not).
- **The game's HUD may differ by state** (gauge fills, highlighted buttons, the portrait orb's content, `tpage76`'s purple centre orb and darker orbs); the new bar must follow every state the game draws, from the matching widescreen page.
- **Draw order:** the new bar must sit where the game's bar tiles were drawn, under text and 3D icons and over the column's end cap; drawing in the wrong bucket or at the wrong time covers them.
- **Memory:** one extra slot at 4x is ~4 MB (0.5 MB compressed): negligible.
- **Licence:** shipping art derived from the game's is the user's decision (section 7); keep exactly what is shipped and its source documented.
