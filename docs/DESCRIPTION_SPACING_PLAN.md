# Item description spacing plan: letters squeezed in the scrolling description box

Written 2026-12-07 (user's request; branch `text-buffer-overflow-2`). Status: **phase 0 done** (log built, runs at 4K and 1080p, sessions 18368 and 864; the wrap found, section 3a). Phase 1 (the fix) **built 2026-12-07** (`[FontFixes] DescriptionSpacing`, section 4b), replay ALL PASSED, installed in the test folder; **checked in game** at 4K and 1080p (sessions 26448 and 27004, section 4c).

Related: [TEXT_SPACING_PLAN.md](TEXT_SPACING_PLAN.md) (`[FontFixes] WideTextLines`: the same squeeze for one-line text; phase 1b there = wrapped paragraphs drawn by `0x432094`, such as the journal), [TEXT_BUFFER_OVERFLOW_PLAN.md](TEXT_BUFFER_OVERFLOW_PLAN.md) (`[Fixes] LongText`, the long letters drawn whole), DEVLOG 2026-12-07.

## 1. Symptom

Item descriptions (inventory: the letter from Andrus, the letter from Comoro, the map) have crowded letters and words that run together ("WELCOMENEPHEW", "YOUMAKE", "YOUMAY"), at 4K and at 1080p (sessions 17304, 24312). The user: it should help every resolution.

## 2. Cause

The same as TEXT_SPACING_PLAN section 2: menus are laid out at the full screen width and pillarboxed to 4:3 by `ui_flush`, which moves each text quad by the mapping of its own centre while every letter keeps its size. Letter and word distances shrink to (4:3 width) / (screen width): **0.75 at every 16:9 resolution**, 0.83 at 16:10, none at 4:3.

`[FontFixes] WideTextLines` keeps the game's pitch for one-line text, but only for glyphs it can link to a text object drawn by draw word `0x432820` (return address `0x432D44`). The description is drawn by other code (phase 0 of the text spacing plan logged it as "not linked": 234 glyphs of the letter in session 8392).

## 3. The description box (static analysis, 2026-12-07)

A scrolling text box widget (its own class, not the text object of `0x432094`):

| Item | Value |
|---|---|
| Draw | `0x445D34` (thiscall, ret 8): if the text changed (`+0x30`), `0x5E92A4` then `0x586E10` (layout); walks the line list from the first line whose index `+0x14` equals the scroll position `+0x08`, each line drawn by `0x446380` (this, line node fields `+0x4..+0x10`, pen x `+0x64`, pen y); y += font line height `+0x18` + line gap `+0x20`; stops at the bottom `+0x70`. Text marked `0x9999` is drawn by `0x446C70` instead |
| Rectangle | `+0x64` left, `+0x68` top, `+0x6C` right, `+0x70` bottom: game screen coordinates; also the clip rectangle of every glyph |
| Font | `+0x48` (font object: `+0x18` line height, `+0x20` line gap, `+0x2C` letter spacing) |
| Layout | **corrected in 3a**: `0x586E10` / `0x587F50` / `+0x1CC` are the box's DirectDraw-surface mode (a cached offscreen surface at `+0x1C8`), not used under the Direct3D renderer: `+0x1CC` stays 0 in both runs |
| Glyphs | `0x446380` calls draw glyph `0x433714` at `0x44676D` (returns to `0x446772`), the box in `edi`, which draw glyph saves at its `[ebp-0x250]`; `0x446C70` calls it at `0x446DDB` (returns to `0x446DE0`), the box in `ebx`, saved at `[ebp-0x258]` |

### 3a. Phase 0 results (sessions 18368 at 4K and 864 at 1080p, 2026-12-07)

- **One box** for every item (`505E5500` at 4K, `4D6D5500` at 1080p), only the `0x446380` path. Rectangle at 4K x 2299..3349, y 485..1328 (1050 x 843 game px); at 1080p 1149..1674, 242..664 (525 x 422). Font line 38 + 3, spacing -3 (the user's text size; the same font at both resolutions).
- **The lines fill the full width:** drawn x extent 1048-1053 of 1050 at 4K (Andrus, Comoro), 521-530 of 525 at 1080p. So the game wraps at the wide (unmapped) width and our 0.75 mapping squeezes it: the cause confirmed.
- **Q2, scrolling (1080p):** the scroll position `+0x08` is a line index. Andrus scrolled 0..12 (10 lines fit the box; at 12 the last 8 rows are shown), Comoro 0..4, the map does not scroll. The scroll range follows the line list, so a narrower wrap (more lines) scrolls further on its own. At 4K everything fits (no scrolling).
- **"laid out for 0 x 0":** `+0x1CC`/`+0x1D0` belong to the surface mode (above); the wrap is elsewhere:
- **The wrap (static analysis after the runs):** the rectangle setter **`0x5E8E54`** (thiscall: left, top, right, bottom; called from `0x667314` (the box `[0x213F3CC]`), `0x675715`, `0x677391`) stores `+0x64..+0x70`, frees the line list (`+0x10`, nodes of 0x1C bytes: `+0x4` text, `+0x8..+0x10` range, `+0x14` index, `+0x18` next; count `+0x18`) and rebuilds it line by line with **`0x5DD7B4`**, which wraps at **`(right - left) - [box+0x7C]`** (`0x5DD816`, the width kept at `[ebp-0x30]`; bytes to be checked when the hook is built). A second breaker, `0x5E6DF4`, computes the same width at `0x5E7287` (its callers `0x5DC371`..`0x5DF4E0`, `0x5E6DDB`..; use to be found).

So the box wraps at its own rectangle's width: **a narrower wrap means a narrower rectangle (or cached width) at layout time**, and the game then makes more lines; its scroll range should follow its own line list (to confirm).

## 4. Design of the fix (phase 1, not built)

On pillarboxed screens: wrap the box at `s` × its width (`s` = the menu mapping's x slope, 0.75 at 16:9), then move each glyph of the box by the box's left edge instead of its own centre:

    X = map(L) + (x - L)

A line then spans at most `s` × W in game space, which is exactly the mapped box. Letter and word distances are the game's own; text size unchanged; the description gets more lines and scrolls further.

Open questions (phase 0 answers them):
- **Q1** Is the cached width `+0x1CC` set to `right - left` by `0x586E10` (so narrowing the rectangle before layout, or the cached width, is enough)? Which code sets the rectangle, and how often (every frame?)
- **Q2** Does the scroll range (scroll bar, the last line reachable) follow the line count?
- **Q3** Which other screens use this box (dialogue, journal, shop, map)? `0x445D34` has five callers: `0x444667`, `0x444D66`, `0x549E77`, `0x5EF6BB`, `0x691E8D`.
- **Q4** How the game-side change is made: a code hook at `0x586E10` (bytes checked first, restored on unload) that lays out with the narrower width, keeping the drawn rectangle as it is.

Setting (phase 1): its own `[FontFixes]` key (experimental, default 1 once checked in game, off with `Stock`), its own file, removable; memory: a few words (the user's memory rule).

### 4b. As built (2026-12-07)

- **`src/text_box.inc`** (plain C, shared with the harness, included by `ui_layout.inc`): `bx_slope` (the layout's x slope for menu text: `g_s / g_sx`, 0.75 at 16:9; with the layout off the cap's slope; 1 at 4:3 or narrower or with the setting off), `bx_wrap_width(L, R, margin, game)` = `(int)((R - L) x slope) - margin`, never wider than the game's; `bx_note` keeps up to 4 boxes drawn this frame (64 bytes), cleared at EndScene (`bx_frame_end`); `bx_place` in `ui_flush` before `ts_place`: a text quad whose centre is inside a noted box (1 px slack) is moved by `map(L) - L`, so the game's pitch is kept.
- **`src/text_box_hook.inc`** (DLL only), five checked patches, all or none (lines moved without the narrower wrap would leave the box): the breakers' stores `0x5DD82B` (`89 4D D0 BA FF FF FF FF`, call + 3 nops; stub keeps every register and the flags but `ecx`, then `mov [ebp-0x30],ecx; mov edx,-1`) and `0x5E7299` (`89 55 D0 89 5D E0`, call + 1 nop; `edx`, then `mov [ebp-0x30],edx; mov [ebp-0x20],ebx`); the box's per-line calls `0x4462FD` (-> `0x446380`), `0x44636A` and `0x446C61` (-> `0x446C70`): a stub notes the box's rectangle (`ecx` = box) and jumps on. An earlier copy of our patch (first load of the DLL) is recognised (E8 at a breaker site; a call out of the exe at a line site). Installed when the layout or the cap is on, independent of the text hook (which is off with every size at 100). All put back at unload; the unload line gives the counts (`description spacing: N wrap(s) ..., M letter(s) moved ...`).
- **Setting:** `[FontFixes] DescriptionSpacing` (experimental, default 1, `Stock` off). Replay test "description spacing" (`BW`, `BX`, `DS` harness commands; mutation: no box noted).
- **To see in game:** the install line `description spacing: in at 5 of 5 sites`; the `text box:` lines (Log=1) should show the drawn width about 0.75 x the box at 16:9 before mapping, more lines and a longer scroll range; letters at the game's spacing inside the box.

### 4c. In-game check (2026-12-07, sessions 26448 at 4K and 27004 at 1080p)

- `description spacing: in at 5 of 5 sites` in both sessions (every load).
- **Wrap:** lines drawn at most 787 of 1050 game px at 4K and 394 of 525 at 1080p: exactly the 0.75 slope. The Andrus letter takes 15 lines at 4K (12 before) and scrolls 0..16 at 1080p (0..12 before); the scroll range follows by itself.
- **Screenshots:** letters and words at the game's spacing (before: "AMAP OFTHE VILLAGE OFMADRIGAL"), every line inside the box, its left edge where the box starts.
- **Seen, not from this fix:** a few uneven gaps after M, S and L ("M AY", "TRUS TED", "L AEN"), from the font's own letter widths now that they are no longer squeezed; a font-spacing matter (as `NamesTooltipsSpacing` did for other fonts), not looked into.
- The unload count line is written only for the first (hardware check) load, where it reads 0: at process exit nothing is logged. Harmless.

## 5. Phases

| Phase | What | Status |
|---|---|---|
| 0 | **Log only** (`Log=1`, `src/text_box_log.inc`): for every description box drawn, one `text box:` line whenever its rectangle, cached wrap size, scroll position or drawn glyphs change: rectangle, `+0x1CC`/`+0x1D0`, font line height and spacing, scroll position, glyph count, lines drawn, the drawn x extent, the screen size; at most 200 lines a session | **done 2026-12-07** (`D3d7Lib.dll` SHA-1 `55fd0e68a447`; sessions 18368 at 4K, 864 at 1080p; section 3a) |
| 0 check | Andrus, Comoro and the map at 4K (no scrolling: all fits) and at 1080p (scrolled to the end) | **done**; other screens (journal, shop, dialogue) not yet seen with this box (Q3 open) |
| 1 | The fix (section 4): the wrap width at `0x5DD816` (and `0x5E7287` if that breaker serves the same boxes) times the mapping's slope, through a checked code hook restored on unload; the box's glyphs (recognised as in phase 0) moved by the box's left edge; replay test with a box drawn and scrolled, mutation-checked | **built and checked in game 2026-12-07** (sections 4b, 4c) |
| 1c | **Scroll bar dragging** (user, 2026-12-07: after the fix): hold and drag the bar, a line at a time; measuring step 1c-0 done 2026-12-07 (sessions 14948, 11128; section 7: the game steps one line on release, only `+0x08` changes) | **built 2026-12-07** (`[Interface] DragScrollBar`, section 7 "As built"); first run's jump fixed; **passed in game at 1080p** (session 23128); 4K not yet seen |
| 1d | **Uneven letter gaps in the description font** (user, 2026-12-07: noted, after the scroll bar): with the squeeze gone, some letters leave a wider gap after them than the rest: after M, S and L ("M AY", "S UGGEST", "TRUS TED", "L AEN", "M ORE"; sessions 26448 and 27004 at 4K and 1080p, section 4c). Not from this fix: the font's own advances at the game's spacing (-3). First: which font file the box uses (its font object, `+0x48`, logged as `font` in the `text box:` lines) and whether it is redrawn by `[Fonts]`; then the cause per letter (cell width vs ink, or the scaled advance rounding); a fix like `NamesTooltipsSpacing` (pair gaps from the ink) if it fits | noted, not started |
| 2 | Wrapped paragraphs of `0x432094` (journal), TEXT_SPACING_PLAN phase 1b, if the same method fits | later |

## 6. Risks

- A narrower wrap makes more lines than a fixed box shows: the box scrolls, but a screen whose box does not scroll would cut text (Q3).
- Re-layout every frame if the rectangle is set every frame and our narrower width differs from the cache: cost and flicker (Q1, Q4).
- The two draw paths (`0x446380`, `0x446C70`): both must be covered.

## 7. Scroll bar dragging (phase 1c; user, 2026-12-07)

**Wish:** hold the bar's thumb and drag it up and down; today the thumb only jumps when the empty track is clicked, which is finicky.

**Known (session 27004 at 1080p, frame captures 7-16):**
- The thumb is one 6-vertex sprite of texture slot `0x62` (uv 0.688..0.723 x 0.484..0.527), drawn through `0x4A9195` in bucket 2, 32 x 27 px at x 1717..1749 (canvas 572..583), right of the box (box right edge 1674).
- Its top moves from y 227 at scroll 0 to y 658 at the last position (canvas 101..292); the Andrus letter scrolls 0..16 there.
- The scroll position is the box's `+0x08` (index of the first line drawn), the line count `+0x18`; the draw walks the line list from `+0x08` (section 3).
- Not found yet by reading the exe: the code that turns a click on the track into a new scroll position, and where the thumb's y is computed. The box draw `0x445D34` does not draw the thumb itself.

**Measuring step (phase 1c-0, built 2026-12-07, `Log=1` only):** `scroll bar:` lines (`src/text_box_log.inc`, `tbx_bar_frame`). Each EndFrame with a description box drawn, one line when the scroll position, line count, thumb, the game's mouse buttons or (while a button is held) the cursor change. Each line gives the box's first ten words (to find any field the bar keeps besides `+0x08`), the thumb rectangle before the layout moves it, the game cursor and its button bytes (`0x3559114`, buttons at `+12`). At most 400 lines. Fed by `tbx_sprite` (every AddTri vertex batch from `0x4A9195` with slot `0x62`) and the box noted by the per-line hook (or `tbx_glyph`).

**Questions for the run:**
- S1: does the game change `+0x08` on its own each frame from another object (a slider value), or only on a click? Writing `+0x08` directly is the simplest way to drag, if it sticks.
- S2: the thumb's track: its top and bottom in game px and how the thumb's y follows `+0x08` (linear in `scroll / (lines - visible)`?).
- S3: what a click on the track does while the button is held (one jump per click, or repeating), so a drag can keep the game's own track click from fighting it.
- S4: arrows or a mouse wheel: does the bar have them?

**First measuring run (session 14948 at 1080p, 2026-12-07):** the `scroll bar:` lines never appeared (bug: the box's frame number was taken before EndFrame raised the counter; fixed the same day, SHA-1 `2a5bc350159e`). The existing `event: click` lines and the `text box:` scroll values still answer part of S3: **each left click on the track moves the description exactly one line toward the click** (above the thumb: up, below: down), about 6 frames after the click, whatever the distance (clicks at frames 703-796 took scroll 4 to 14, one line each; a click at y 293 with the thumb at 227..255 gave scroll 1). Clicks on the thumb itself: not yet told apart. Still open: S1, S2 (from the logged words), what a held button does, S4.

**Second measuring run (session 11128 at 1080p, 2026-12-07; 330 `scroll bar:` lines; the user: dragging does not work, the game has no such feature):**
- **S1:** the box's first ten words never change except `+0x08` (scroll): `+0x0C/+0x10/+0x14` pointers, `+0x18` = 25 (lines of the Andrus letter at 1080p), `+0x20` = 1, `+0x24` = 8. No other field follows the bar, so writing `+0x08` should be all a drag needs (the draw walks the lines from it; to confirm in game). The last position seen before was 16 = 25 - 9, so probably `max = +0x18 - (+0x24 + 1)` (to confirm).
- **S2:** the thumb is 27 px tall and moves 26.9 px per line: top = 227 + 26.9 x scroll (scroll 0..14 logged: 227, 253, 280, ... 604), so the track is (max + 1) thumbs long, 227..685 at 1080p (game px, before the layout).
- **S3:** the game acts **on release**, one line toward where the button went down, whatever happens while it is held: holding does nothing, a drag gives at most one line. A press that starts on the thumb and is dragged away sometimes gives nothing (frames 352 and 408), sometimes one line.
- **S4:** no arrows; the mouse wheel does nothing (the button bytes show only the left button, `0x80` in byte 0; the user).

**Design (proposed, nothing built):**
- **Start:** a left press on the thumb (the cursor inside last frame's thumb rectangle, game px). From then until release the left button is hidden from the game (cleared in the DirectInput state `dinput_mouse.inc` hands it), so the game's own one-line step never fires.
- **While held:** the thumb follows the cursor smoothly, kept where it was grabbed (grab offset), clamped to the track; the text follows by whole lines: `+0x08` = round((thumb top - track top) / step), clamped to 0..max. The thumb drawn at the cursor's position, not the line's, by moving its sprite in the layout (`0x4A9195`, slot `0x62`).
- **Release:** the thumb goes back to its line's place (the game draws it there itself).
- **Clicks on the track** keep working as today.
- **Setting:** `[Interface] DragScrollBar` (or `[Fixes]`), own file `src/scroll_drag.inc`, Stock off; replay test with a frame of the thumb and a held button (cursor and buttons as harness stand-ins). Memory: a few words.
- **Text by whole lines** (the box draws whole lines from an index); pixel-smooth text would need the lines offset and clipped at the box's edges: much more work, only if line steps are not enough.

**Earlier design sketch (before the runs):** when the left button goes down on the thumb, start a drag; while it is held, map the cursor's y on the track to a line index (snapping a line at a time) and set `+0x08`; keep the game's track click out of the way during a drag (DirectInput filter in `dinput_mouse.inc`, or ignoring it in the game's handler once found). Its own `[Interface]` or `[Fixes]` switch, own file, Stock off. The cursor's mapping on menus (`HudMouse` / pillarbox) must be undone first: the bar is drawn at the mapped x.

**As built (2026-12-07, `[Interface] DragScrollBar`, experimental, default 1, Stock off):**
- `src/scroll_drag.inc` (plain C, shared with the harness, included by `ui_layout.inc`): `sd_thumb` in `ui_flush` (menus, before anything is moved, also at 4:3) finds the thumb (`0x4A9195` sprite, slot `0x62`, 6 vertices, right of the box drawn this frame), remembers it and the game cursor; during a drag it moves the thumb's y to the cursor (minus the grab offset, kept on the track) and writes `+0x08` = the nearest line, 0..max (`+0x18 - (+0x24 + 1)`). The step starts at the thumb's height and is learned from where the game draws the thumb once the scroll changed. `sd_button(down)` decides at a press (cursor on the thumb, box and thumb seen in the last two frames, something to scroll) and hides the button until the real release, which is hidden too. `sd_frame_end` (EndScene) ends a drag when the box or thumb is gone.
- DLL: `dinput_mouse.inc` clears the left button (byte 12) in `GetDeviceState` and button-0 events (and peeks) in `GetDeviceData` while `sd_button` says so (main thread only); the mouse is hooked when `DragScrollBar` is on too. The box comes from the per-line hook (`text_box_hook.inc`, `sd_box`): its three line sites are installed for `DragScrollBar` alone, the two wrap sites only with `DescriptionSpacing` (the install line is now `description box hooks: in at N of M sites (...)`).
- Log (`Log=1`): `scroll drag: start, scroll s of max (lines, +0x24), thumb top, step (learned / the thumb's height), grabbed ...` and `scroll drag: end (released), scroll s`; the unload line counts the drags.
- Replay test "scroll drag" (harness `SB`, `MB`, `SS`, `DG`).
- To check in game: the drag at 1080p and 4K, the text at the end of the drag (`max` right: the last line at the box's bottom, no empty lines), the game's own track clicks unchanged, no stray click after a drag.

**First in-game run (session 21984 at 1080p, 2026-12-07; the user: the drag works, but on release the thumb jumps to the bottom):**
- **The game keeps the thumb's place itself** and works it out again only when it handles a track click: during the drag it kept drawing its thumb at the top (y 227) while `+0x08` went to 8 or 16; the next click (after the release) put it at the scroll's place, the bottom. Writing `+0x08` moves the text but not the game's thumb.
- **The step was wrong:** the thumb's height (27.4 px) was taken as the step; the game spreads a fixed track over the scroll range: `trunc(227 + scroll x 431 / max)` at 1080p (17 lines, max 8: 54 px a line, 280, 334, ... 658; 25 lines, max 16: 26.9). At 4K the thumb's top at line 0 is 455.625: the track is canvas 101.25 + 191.56, scaled by H / 480. So a 17-line description reached its last line halfway down.
- `max = +0x18 - (+0x24 + 1)` confirmed: 8 with 17 lines, 16 with 25.

**Fixed (2026-12-07, `D3d7Lib.dll` SHA-1 `d6e651454119`):** the step is the track (canvas 191.5625 x H / 480) over max, the track's top canvas 101.25 x H / 480; after a drag the thumb is drawn at its line's place until the game draws it there itself (`g_sdStale`), and while it is out of date a track click is taken over (hidden from the game, one line toward the click on release), because the game would step from where it last had the thumb. Replay "scroll drag" updated (game thumb left at the top during the drag, 17 lines: line 3 at y 400, the takeover click: 16 -> 15).

**Second in-game run (session 23128 at 1080p, 2026-12-07; build `d6e651454119`): passed.** 32 drags, on a 25-line description (step 26.938) and a 17-line one (53.877). Every drag starts where the thumb is drawn after the last one (e.g. scroll 4: top 335.566 = 227.813 + 4 x 26.938), the scroll follows the cursor a line at a time both ways and reaches 0 and the last line (16 of 16, 8 of 8); the value at release is kept, no jump. Ten screenshots: the thumb's middle at the line's place (scroll 3 of 8: y 403; 1 of 8: 296; 0: 242; 7 of 8: 619, in 1080p px), the text matching. Two presses landed 4-6 px above the drawn thumb (y 572 with the thumb at 578, 277 with it at 281.7): taken as track clicks, one line up (13 -> 12, 2 -> 1), as the game would; the grab margin is 2 px. Afterwards, with no drag, the game's own arrow/track steps worked as before. Not yet seen at 4K.

**Grab margin (2026-12-08, the user):** `[Interface] DragGrabMargin` (default 8 px at 1080p, scaled with the height; 2 = the first build's margin) so the near misses above grab the thumb; the two can be compared in game.

**Grab margin checked (session 9860, 2026-12-08):** grabs from 0.8 px above to 3.9 px below the thumb; the user: much more forgiving.

**The black box in the track (the game's own, 2026-12-08):** with the thumb the game always draws a second `0x4A9195` sprite after it: slot `0x4D` (`tpage77`), one texel (250, 1) = opaque black, at a fixed place just below the thumb's top place (canvas 574.2-581.7 x 114.4-127.5). Drawn after the thumb, it covers the thumb at scroll 1 (in the unmodified drawing too). Purpose unknown (most likely a scroll-bar piece with an empty texture rectangle). It could be dropped in `sd_thumb` (the sprite right after the thumb, slot `0x4D`, that rectangle); not done.

**Traced (session 11672, 2026-12-08; DEVLOG):** the box is the game's black fill brush (record `0x3556360`, a 1 x 1 texel of page 77, set up at `0x6863E3`), queued by the inventory draw at `0x667C97` right after the thumb (`0x667A8A`) and the track (`0x44C8DC` at `0x667C3B`). It covers a brass thumb painted into the background tile (`exatru.b16`, texels about 177-185 x 124-137): deliberate, but drawn after the live thumb, so it hides it at scroll 1. A fix would draw it before the thumb (not dropped: the painted thumb would show).
The thumb sprite itself is cut from that same picture: slot 0x62 holds `exatrd.b16` (identical to `exatru.b16`) in the inventory, and texels 176-185 x 124-135 are the painted thumb.

**Fixed as an option (2026-12-08, the user): `[Fixes] ScrollThumbOnTop`** (`src/thumb_cover.inc`, default 1, Stock off): the cover is drawn again in the menu background tiles' bucket, so it still hides the painted thumb and the live thumb is drawn over it. Replay "scroll thumb on top".

**Checked in game (session 20132, 1080p):** the thumb whole at scroll 0-3, the cover in bucket 0. The game's cover is half a texel short at the bottom (ends at canvas 127.5, the painted thumb's orange bottom row 135 spans 127.06-128.0), so a thin orange line shows below it, in the unmodified game too; since 2026-12-08 our copy of the cover ends at canvas 128.25 (user); checked in game (session 16968): the line is gone. A texture edit instead of this fix was weighed and is not cheaper (DEVLOG 2026-12-08).
