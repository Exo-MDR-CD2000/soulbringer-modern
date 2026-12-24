# Options controls, compass and cursor filtering

**2026-12-20 update.** DialogBoxes now ships on by default. It redraws the overlapping options rows and knob before the box, selects the original released and pressed artwork independently, and scales each label press to screen height / 480. Session 27844 verified all three dialogs at 4K. HudCompass stays off by default. The general filtering proposals below remain on hold.

## Implemented fixes (2026-12-21, unreleased)

`OptionsScreen`, `HudCompass` and `SharpCursor` are independent live switches in `Fixes`. All default to 0. `DialogBoxes` defaults to 1. Stock disables all four. The general device-level proposal below remains deferred.

- `src/options_screen.inc` checks the Options fingerprint, six tiles and complete 16- or 22-piece group. It restores the last texel, redraws once before the dialog and leaves hitboxes, slider travel and the stretched Quit width alone. The five right-side labels use the game's pressed indices. Bottom buttons use their selected face. Above 480p the renderer adds height / 480 minus the game's existing one pixel. At 2160p the five downward corrections are 4.5, 1.5, 1.5, 0.5 and 1.5 px in row order. These scale by height independently of press state. They are calibrated offsets, so exact centering at other resolutions or font sizes needs checking.
- `src/hud_compass.inc` checks the pivot and UV corners on page 89. Rotating a square changes its bounds. The old fixed bounds excluded all 48 matching draws examined. The new code retains the placed vertices and samples [12,52) on each axis, after bar placement.
- `src/ui_layout.inc` checks a 32 px square, bucket 2, materials 0x52 through 0x54 and all corners of a 32 px atlas cell. The renderer preserves animation, hotspot and CursorSize, then draws the cursor in its own sharp pass. See [renderer details](RENDERER_API.md). The layout skips 4:3 and narrower screens.

## World captures

SharpPlayer and SharpNPCs are independent experimental Fixes switches, off by default. The character options were verified in session 19944. SharpMovementTrail is a separate experimental switch, off by default. The maintainer confirmed the fix in play on 2026-12-24 without new screenshots. For future regression checks, compare a new click with isolated sparkles and spells in the same scene. Check the movement trail line for candidates, matched quads, successful sharp draws, restored runs, errors and pending ranges. The earlier bucket sample precedes these per-run changes. Keep the cursor and compass fixes separate from world geometry.

1. With FrameCapture enabled, use F11 from a fixed camera at rest, immediately after clicking a distant destination, then several times while the trail is visible. Compare the appearing and disappearing draws, positions, UVs, material and depth. Page 89 contains sparkles used elsewhere. Its presence alone cannot identify the trail.
2. Capture player and NPC together in good light at normal and maximum zoom. Include a nearby enemy if available. Compare repeated poses with the source pages. The depth-sorted calls lack per-vertex details in current captures. Confirm sampler state and ownership before changing anything.
3. Preserve occlusion, transparency, lighting and animation. A final overlay pass like SharpCursor would place world objects over foreground geometry. Do not change an entire bucket based on a UI observation.

### Reading world diagnostics

Use the existing Log=1 and FrameCapture=1. Compare the numbered calls and their indented details with the matching screenshot. No new switch is required.

- For 0042C76B, group the page 0x59 sprites by particle parent (return address, zero if unverified). Compare the curved trail with isolated sparkles at rest and unrelated spells. Session 15008 had both on the same page.
- For 00552D40, group by batch and parent. Match each quad's screen bounds to the actor and its UVs to the artwork. In session 15008 materials 0x37 through 0x3B accounted for 24 triangles in all 75 captures. The other observed materials, 0x22 through 0x35, disappeared in 19 outdoor frames. These are leads for comparison across equipment, locations and NPCs. No actor names are inferred from slot numbers.
- Read filter rows in application order. Use only successful HRESULTs. For min and mag, 1 means point and 2 means linear. A bucket reading describes the state after application. It does not establish that every sprite reached the screen or that a downstream wrapper preserved the state.

## Original investigation (2026-12-07, historical)

The following sections describe the original implementation and proposals. Sections 1-5: a fix for the options screen alone; section 6: the alternative, turning the smoothing off at the source for every menu and HUD piece (preferred if it is ever built).

**Decision (user, 2026-12-07):** `[Fixes] HudCompass` and `[Fixes] DialogBoxes` ship **off** (0): moving single pieces between layers cannot make every piece sharp (the in-game quit box stays smoothed), so the original look is kept until the smoothing can be removed completely (section 6). The two fixes stay in the code, off, until then.

Related: DEVLOG 2026-12-07 "compass and quit/load box smoothed" and "compass and dialog box, first in-game run"; `src/dialog_boxes.inc`, `src/menu_orbs.inc` (the same method).

## 1. The problem

- The game draws two kinds of 2D pieces: **tiles** (caller `4B686A`, bucket 0), drawn sharp, and **sprites** (caller `4A9195`, bucket 2), drawn smoothed. At 4K the sprites look blurry next to the tiles. The renderer draws bucket 0 before bucket 2 in each pass.
- `[Fixes] DialogBoxes` makes the "Quit the game?" / "Load this game?" box sharp by drawing its three sprites again in the background tiles' bucket. That only works when the box is the first sprite in its pass: the main menu's quit box and the save list's load box.
- **From the in-game options** the quit box shares a pass with the options screen's own sprites, drawn before it (session 6180, capture 14, screenshot `SBM_6180_002`). Moved to bucket 0, the box went under them, so `DialogBoxes` now leaves it as the game draws it (smoothed).
- The options screen itself has the same smoothing: its rows, value plates, sliders and buttons are sprites over the six background tiles.

## 2. What the options pass holds (capture 14, 4K)

| Calls | What | Material | Canvas |
|---|---|---|---|
| 2-12 | background, six tiles | 66-6B | full screen |
| 14, 46, 50, 54 | long rows / button bodies | 64 | e.g. 275-366.667 x 440.625-476.25 |
| 16, 28, 34, 40, 48, 52, 56 | plates, slider knobs, button faces | 63 | e.g. 291.5-348.167 x 450-466.667 |
| 18-26 | the five option rows (Blood ... Always Run) | 67 | 213.333-295.833 x 31.778-220.222 |
| 30-44 | slider ends | 69, 6B | 161.5-170.833 / 468.167-477.5 |
| 58-62 | the quit box (when open) | B, C, C | 213.333-426.667 x 120-300 |
| 86 | cursor | 52 | |

Text is bucket 3 and stays on top in every case.

## 2b. Measured (session 15904, `SBM_15904_001`, capture 8: in-game options with the quit box open)

Share of 1-2 px colour runs along rows in a 120 x 135 px grid (about 0.9 = smoothed, 0 = sharp at 4K):

| Piece (capture 8 call) | Canvas | Score |
|---|---|---|
| background tiles, the pipes around the rows | | 0.0-0.1 |
| quit box (58-62; left as drawn by `DialogBoxes`) | 213.333-426.667 x 120-300 | 0.8-0.9 |
| option value plates (18-26, material 67, texels 0-99 x 34-71) | 213.333-296.5 x 31.778-220.222 | 0.6-0.7 (half covered by the box) |
| slider knobs (28, 34, 40, texels 73-92 x 22-59) | 243.167-287.167 x 260.444-374.889 | 0.5-0.8 |
| slider ends (30-44, texels 194-205 / 50-61 x 32-49) | 161.5-170.833 and 468.167-477.5 | 0.4-0.7 |
| Load / Save / Quit / Resume (46-56 and 14-16: a body 74-183 x 178-215 and a face 120-187 x 188-205 each) | e.g. 83.333-175 x 384.375-420 | 0.5-0.9 |
| cursor (86, its own pass) | | |

So the whole set of pieces in section 2 is smoothed; only the background is sharp. Texel fit not checked yet (e.g. the value plates: 99 x 37 texels sampled in about 99 x 36 of space).

## 3. Proposed fix (not built)

A new experimental switch, e.g. `[Fixes] OptionsScreen`, in its own file like the other sharpness fixes:

1. In a menu pass whose six background tiles are the options screen's, take **every** sprite that is drawn over the background (the rows, plates, knobs and slider ends above), in their order, and draw them again in the background tiles' bucket, the same way `menu_orbs.inc` does. Where a piece samples exactly one texel less than its space (the game's usual flaw), widen it by one texel.
2. With that in place the in-game quit box comes after pieces that are themselves in bucket 0, so `DialogBoxes` can take it too: the rule "leave it if another sprite came first" becomes "leave it if a sprite that is still in bucket 2 came first".
3. The cursor (material 52) and anything after the box stay sprites (bucket 2), so they stay on top.

## 4. Things to check first

- Which pieces are **animated or scaled** (slider knobs move; buttons may have pressed pictures, as the menu orbs do): moving pieces may need to stay smooth, or their texel grid would jump.
- Whether the pieces' texture rectangles line up with their space (one texel short or not), piece by piece, from a frame capture.
- The same screen is reached from the main menu (Options) and from the game (Escape): both need a capture.
- Whether other screens (save list rows, main menu buttons, inventory and character screens, journal) have the same layering: one rule for "all menu sprites over the background" might cover them all, but it would change many screens at once.

## 5. Risks

- A sharp options screen is a visible change to a whole screen; mixed sharp and smooth pieces would look worse than all smooth. Either all of its pieces or none.
- Draw order inside bucket 0 follows the order we draw them again in; overlapping pieces must keep the game's order.

## 6. Alternative: no smoothing for menu and HUD pieces at all (set aside)

**Idea (user, 2026-12-07):** instead of moving single pieces into the sharp layer, stop the smoothing itself.

**Why it should work.** The smoothing is the texture filter the original renderer sets on the Direct3D 7 device before it draws each layer: point sampling for the background tiles (bucket 0), linear for sprites (bucket 2). Soulbringer Modern already holds that device (renderer + 0x21FC8; TEXTURE_LOADER_PLAN section 9: "sampling, per draw ... through `SetRenderState` / `SetTextureStageState`"). It can patch entries of the device's own vtable in place, as `dinput_mouse.inc` does for DirectInput (never replace the vtable pointer; restore on unload; the renderer DLL is loaded twice). Then:

- wrap the device's draw calls (`DrawPrimitive`, `DrawIndexedPrimitive` and the strided/vertex-buffer forms the renderer uses: to be found in phase 0);
- for a draw of pre-transformed vertices with `rhw` >= 0.99 (the UI; the world is `rhw` < 0.1, CLAUDE.md "UI vs world") while the magnification/minification filter is linear: set point sampling for that draw and put the renderer's value back right after;
- the world, 3D models in menus and anything not drawn flat stay as the game draws them.

**What it would give:** every menu and HUD sprite sharp in one place (options screen, the in-game quit box, the compass, the orbs, anything not found yet), with the draw order untouched, so nothing can end up under something else. The redraw parts of `HudOrbTops`, `MenuHudOrbs`, `HudCompass` and `DialogBoxes` would no longer be needed; their one-texel corrections would still be useful.

**Downsides and open points:**

1. **All or nothing.** Some pieces probably look better smoothed. Text is drawn from enlarged font pages and needs the smoothing: exclude texture slots `0x4E`-`0x51` (and our own `0xF0`-`0xF3` where it matters). Scaled pictures (portraits, item pictures, loading-screen art, journal images) may look blocky: exceptions, or the switch limited to menus and HUD.
2. **One texel short everywhere.** The game samples many pieces one texel short of their space (HUD tiles, orbs, the dialog box, possibly the options value plates: 37 rows in 36). Smoothing hides it; sharp shows a doubled row or column. Every screen would need checking.
3. **Animations** (the compass growing, a slider being dragged) step slightly while moving.
4. **DXWrapper** (`Dd7to9`) is in between: the device we patch is its Direct3D 7 front, which converts the filter states to Direct3D 9 sampler states. Expected to pass through; to confirm in game.
5. The renderer may set the filter once per bucket or per material; the wrapper must restore exactly what it found, or the world could change.

**Phases (proposed):**

| Phase | What | Exit |
|---|---|---|
| 0 | Logging (`Log=1`): every texture-stage filter the renderer sets and which bucket/draw it is set for; which draw calls the renderer makes | the cause confirmed: linear for bucket 2, point for bucket 0 |
| 1 | `[Debug]` test switch: point sampling for every flat draw except the font slots | user compares whole screens in game (options, quit box from both places, HUD, inventory, journal, conversations, loading screen) |
| 2 | If liked: a `[Fixes]` setting (Stock off); exceptions from phase 1; the redraw parts of the four fixes retired, their texel corrections kept | screenshots measured sharp, nothing out of order |
