# Widescreen HUD: plan

**Status (2026-12-06): plan only, nothing built.** The user's idea; build only when the user says so.

## 1. Goal

A HUD made for 16:9: the bottom bar runs the full width of a 16:9 screen with its proportions intact, instead of being stretched (`Hud=stretched`) or kept at its 4:3 width with the world showing beside it (`split`, `center`, `right`). The extra length is new pixel art that extends the game's own (longer pipe runs, new end pieces), redrawn or extended by the user. **It ships with Soulbringer Modern** (user's decision, 2026-12-06, section 7).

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

**3.1 The shape.** At 16:9 the bar spans the whole width; the column keeps its place at the right edge, standing on the bar's right end as in the original picture. The game's own bar (orbs, portrait, gauges, buttons) stays in the middle at its 4:3 size and position (as `split` today), so nothing interactive moves. The new art fills the two sides: at 4K, 2880 px of 4:3 bar plus 480 px on each side (about 107 canvas units each side at the bar's scale of 4.5 px per unit).

**3.2 Where the new art lives.** The game's pages are full, and the game's draw calls address fixed rectangles of them, so the extension cannot go into the original pages. Instead:

- the proxy creates **texture slots of its own** for the extension pieces (as the EAX notice does with slot `0xF0`: created inside the game's texture creation, written with `fpg_write_pixels`, recreated after `DestroyAllTextures`), at the HD size if an HD pack is in use (4x: 1024x1024), else 1x or 2x;
- at each gameplay frame with the bar on screen (`g_fBar`), it **draws the side pieces itself** (`ui_draw_quad`) in the bar's bucket, behind the game's bar pieces where they meet, and moves with `MaxAspect`, the fade (HUD_FADE_PLAN) and Stock (off);
- the gauge fills (tpage76/77) and anything animated stay the game's; the extension is static art (pipes, end caps, perhaps a decorative orb).

**3.3 The art.** The user draws the pieces, extended from the game's own pipes (section 5). A piece list (left run, right run, two end caps, joins to the game's bar ends, the join under the column) is fixed in Phase 0 from the game's actual UV rectangles, so the joins line up pixel for pixel.

**3.4 How the art is stored and shipped** (decision in section 7):
- **(a) Finished art in the zip** (`SoulbringerModern\hud\wide_*.png` or a raw 16/32-bit format the DLL reads without a C runtime): simplest; ships pixels derived from the game's.
- **(b) Only the new pixels in the zip**, combined at runtime with the player's own `tpage74/76.b16`: the shipped files hold the user's drawn parts plus a list of rectangles copied from the game's pages when the game uploads them. Ships the least game-derived content; more code.
- **(c) HD version** for players with the HD pack: the same pieces drawn from the HD page (`HDTextures\hd_b16\<hash>.raw`) at 4x, or a 4x version of the art. Decided after (a)/(b).

**3.5 Setting.** `[Interface] Hud = wide` (a fifth layout: bar full width, column at the right edge), or a separate `WideBar=1` on top of `split`. Off with `Stock`. In the shipped ini, `SETTINGS.txt`, README.

## 4. Things to keep working

- **Clicks:** the side pieces are decoration only. Clicks on them must reach neither the game's HUD buttons nor the world in a surprising way: today the area beside the 4:3 bar is world (`ui_hud_dead` keeps the game's cursor out of its own HUD there). With art there it should count as HUD (no world clicks through it), which `ui_hud_dead` already does for the bar's line.
- **What the extension covers:** the world strip beside the bar becomes HUD; with the HUD fade (HUD_FADE_PLAN) it fades with the bar.
- **Tooltips, messages, combat numbers** drawn over the bar's area keep their places (the quest message is centred over the bar).
- **Aspect cap** (`MaxAspect`): the bar extends to the capped edges, not the screen's.
- **Resolutions:** sized from the screen like everything else; 16:10 and narrower need shorter side pieces (cut, not stretched), wider than 16:9 is not a focus.
- **Layout=0, Stock, `Hud=stretched`:** the game's own HUD, no extension.

## 5. Making the art

- **Source:** the five pages above (and their HD versions). A tool (`tools/hud_pages.py`, Phase 0) exports them to PNG with transparency, and the bar's actual pieces as the game draws them (from a frame capture's UV rectangles) to a layout sheet at 1x and 4x, with guides where the joins are.
- **Drawing:** the user extends the pipes and end caps in any editor that keeps 1-bit transparency at 1x (or full alpha at 4x); the tool checks the joins against the game's pixels and converts the result into the shipped format.
- **Preview:** a replay-harness mode or a small tool composes the full 16:9 bar (game pieces + new art) into a PNG before any game build.

## 6. Phases

| Phase | What | Exit check | Status |
|---|---|---|---|
| 0 | **Map the bar**: from frame captures (`FrameCapture=1`, existing logs if they hold a gameplay capture), every bar/column piece: page, UV rectangle, screen rectangle, draw order; `tools/hud_pages.py` exports pages and a layout sheet. No game build needed if a capture exists. | A table of the bar's pieces; the user has the sheet to draw on. | not started |
| 1 | **Art**: the user draws the side pieces; the tool checks the joins and makes a 16:9 preview. | User happy with the preview. | not started |
| 2 | **Drawing in game**: own texture slots, pieces drawn beside the game's bar, `Hud=wide` (or `WideBar`), clicks as section 4; replay tests (placement at 4K and 1080p, MaxAspect, Stock and Layout=0 untouched, order behind the game's ends). | Replay ALL PASSED; user's F11 screenshots at 4K. | not started |
| 3 | **HD version and shipping**: 4x art or pieces from the HD page; packaging (`make_release.sh`), installer, README credit and licence note. | Zip checked; user's play test with and without the HD pack. | not started |
| 4 | **Other aspects** (16:10, 1440p, 1080p): piece lengths per aspect. | Deferred resolution pass (ROADMAP "Later"). | not started |

## 7. User's decisions

| Question | Decision |
|---|---|
| Build it? | not yet (user, 2026-12-06: plan first) |
| Ship the art with the mod? | **yes** (user, 2026-12-06): it is derivative work and in the mod's scope. **This is an exception to the standing rule "never commit or redistribute game files"**, for this art only, decided by the user; to be noted in README/CHANGELOG with what it is derived from. Recommended: store it as in 3.4 (b), so the zip carries the user's drawn pixels and the game's pixels come from the player's own copy |
| Storage: (a) finished art / (b) new pixels only / (c) HD | open (proposed: b, then c) |
| Setting: `Hud=wide` or `WideBar=1` | open |
| Column: keep at the right edge on the bar's end | open (proposed: yes, as the original picture) |
| Default on or off | open (proposed: off until play-tested) |

## 8. Risks

- **Joins:** the game draws its bar ends with bilinear filtering; our pieces must match colour and edge at every scale (1x/4x, with and without the HD pack, compressed DXT1 or not).
- **The game's HUD may differ by state** (gauge fills, highlighted buttons, the portrait orb's content); the side pieces must not depend on any of it.
- **Draw order:** the pieces must sit behind the game's bar ends and under text and 3D icons; drawing in the wrong bucket or at the wrong time covers them.
- **Memory:** one extra slot at 4x is ~4 MB (0.5 MB compressed): negligible.
- **Licence:** shipping art derived from the game's is the user's decision (section 7); keep exactly what is shipped and its source documented.
