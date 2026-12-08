# Report: white lines above and below wrapped text (space quads), and letter spacing

Written 2026-11-30. Status: **fix implemented 2026-11-30** (commit after `2734a25`; the setting is `[FontFixes] HideSpaceQuads=1` since 2026-12-07 (`[Fixes]` from 2026-12-05, `[Debug]` before; old places not read), replay test "space quads" with a mutation check; **confirmed in game by the user 2026-12-01**). As built, the rule sits in `ui_flush`'s per-quad loop (each quad's 6 vertices set to its first), logged as kind `Z` in frame captures. This report is the reference for the fix and for undoing it: section 6 says how to go back to the state before it.

Related: [DEVLOG.md](DEVLOG.md) (2026-11-30 entry pointing here), [TEXT_SCALING_PLAN.md](TEXT_SCALING_PLAN.md) (text hook, section 3a: the layout code), [HD_FONTS_PLAN.md](HD_FONTS_PLAN.md) (redrawn fonts), [RENDERER_API.md](RENDERER_API.md) (drawing model).

---

## 1. Summary

- **Symptom (user, 2026-11-30):** on the map item's description screen (inventory → click the map) the text has short white/grey lines above and below its lines.
- **Cause:** the game draws a quad for every **space character** in wrapped text. A space has no texture (material 0) and zero height in the font files; the glyph flush adds ±1/32 px to its corners, so the "empty" quad is 1/16 px tall, straddles a pixel row, and the graphics card draws it as a **1 px tall line**, as wide as the space (8 px at 200 % text size, 4 px at the original size). It is drawn at the **top of its text line**, so the lines show above one line of text and below the line before it.
- **Not caused by the recent fixes** (portrait, EAX): the same quads are in sessions since 2026-11-21, and **also without the text hook**, i.e. the original game draws them (4 px wide then). The text hook doubled their width, which made them noticeable.
- **Not a map-screen styling problem**: decoupling the map text (per-place font copies, `[Text.Screens] Map`) controls text *size* and would not remove the lines.
- **Proposed fix:** the proxy collapses every text quad that has no texture (material 0) to zero area before the renderer draws it; zero-area triangles are never rasterized. Layout, wrapping and every visible letter stay exactly as they are. Behind a `[Debug]` switch so it can be turned off without a rebuild.
- **Letter spacing** (user's follow-up question): a separate issue, not affected by this fix. Section 7.

---

## 2. Evidence

### 2.1 Screenshot

`Screenshots\SBM_14812_001.bmp` (session 14812, 3840 x 2160, `Hud=right`, text 200 %). Map item description panel at the right, three lines: "MAP OF MADRIGAL", "A MAP OF THE VILLAGE OF MADRIGAL AND ITS SURROUNDING AREA.", "WEIGHT: 1". Zoomed (crop 2180-2900 x 470-660): short grey dashes, about 8 x 1 px, above and below the lines at irregular x positions; none on the letters themselves. The title "MAP OF MADRIGAL" in the middle panel has none.

### 2.2 Frame capture 24 (paired with the screenshot)

`SoulbringerModern_SoulbringeVCnoeax_14812.log`, `FRAME CAPTURE 24`. Text batches from the glyph flush (caller `0x0042B0BC`, bucket 3):

| # | Material | Vertices | Decoded | Glyph quads |
|---|---|---|---|---|
| 32 | **0** (no texture) | 36 (6 glyphs) | `??????` (no font) | `(2812.969, 548.969) 8.063 x 0.063`, `(2860.969, 548.969)`, `(3040.969, 548.969)`, `(2299.969, 580.969)`, `(2401.969, 612.969)`, `(2408.969, 612.969)`, all 8.063 x 0.063 |
| 34 | **0** | 60 (10 glyphs) | `??????????` | `(2354.969, 484.969)`, `(2392.969, 484.969)`, `(2299.969, 516.969)`, `(2316.969, 548.969)` … `(2756.969, 548.969)`, all 8.063 x 0.063 |
| 36-50 | `0x50` | 60 each | "drigalAmap", "ofthevilla", "geofMadrig", "alanditssu", "rroundinga", "reaWeight1" | the description's letters, font `16xY` |
| 52 | `0x51` | 12 | ".:" | |
| (centre panel) | `0x50` | | "MapofMadri", "galMapofMa" | the title, no material-0 batch |

The material-0 quads' y positions are 484.969, 516.969, 548.969, 580.969, 612.969: one per text line (line step 32 px at 200 %), at each line's top (letters sit lower by their y offset, 4 texels x 2). Their x positions fall between words: they are the spaces of the wrapped paragraph.

### 2.3 History: when the quads appear

From every session log that drew item text (`grep 'AddTri +0042B0BC +b=3 m=0 '`):

| Session | Date | Text hook | Space quads in captures | Quad size |
|---|---|---|---|---|
| 27456 | 2026-11-21 22:04 | **off** (did not exist yet) | 4 | **4.063** x 0.063 |
| 12448 | 2026-11-23 18:31 | on (200 %) | 2 | 8.063 x 0.063 |
| 27032, 22252 | 2026-11-23 | on | 6, 6 | 8.063 x 0.063 |
| 10752 | 2026-11-24 | on | 10 | 8.063 x 0.063 |
| 3884, 16048, 20048, 27772, 26060 | 2026-11-24 … 2026-11-27 | on | 4-6 | 8.063 x 0.063 |
| 14812 | 2026-11-30 | on | 6 | 8.063 x 0.063 |

So: present from the first session that captured item text, before any text scaling; their width follows the text size (4 → 8 px). The Stock session 12648 (`[Debug] Stock=1`) has none, but it never showed item text, so it neither confirms nor contradicts.

---

## 3. Mechanism

1. **Font data** (`data\*.fnt`, TEXT_SCALING_PLAN section 3): each character record has a material (font texture `0x4E`-`0x51`, or **0 = no glyph**, used by the space), a texel rectangle, a width and a height. The space has material 0, a width (4 texels in the 16x fonts) and height 0.
2. **Layout** (`0x432094` draw paragraph → `0x432820` draw word → `0x433714` draw glyph → `0x626480` add glyph): in the wrapped-paragraph path the space is laid out like a letter and passed to add glyph, so it gets a record in the material-0 batch. (The title is drawn by another path that steps over spaces without adding a glyph: no material-0 batch there.)
3. **Text hook** (`text_scale.inc`): scales width, height and y offset of every record, so the space becomes 8 wide (still 0 tall) at 200 %.
4. **Glyph flush** (`0x42B024`): copies the corners and adds the global offsets (`0x3678450`…): the corners end at .969 / .031, i.e. **−1/32 and +1/32** around the integer position. A zero-height quad becomes **1/16 px tall**, spanning e.g. y 548.969 … 549.031.
5. **Rasterization:** Direct3D 7 samples pixels at integer coordinates (pixel centres at x.0, y.0; Direct3D 10 moved them to .5). A quad from y 548.969 to 549.031 contains the sample point y = 549.0, so one row of 8 pixels is drawn. A width-8 quad from x 2812.969 to 2821.031 covers 8 sample columns.
6. **Colour:** material 0 binds whatever the renderer has in texture slot 0 (not a font page); the vertex colour is the text's. The result is a grey/white dash. *Open point: what slot 0 holds; not needed for the fix.*

Why it is easy to see now: at the original size the dashes were 4 x 1 px on a 1024 x 768 screen; with the text hook they are 8 x 1 px, at 4K right next to large, sharp letters.

---

## 4. Proposed fix

### 4.1 What

In the proxy's UI pass (`src/ui_layout.inc`, `ui_flush`), for every recorded buffer from the text caller (`C_TEXT`, `0x0042B0BC`) whose material is **0**, set every vertex's x and y to the buffer's first vertex, so each triangle has zero area. Zero-area triangles are never rasterized by Direct3D. Nothing else changes: the vertex count, the call sequence to the renderer and all textured glyphs stay as they are.

Placement: in the main loop of `ui_flush`, before the rigid/stretch decision (today near `w = bx - ax; h = by - ay;`, about line 635), roughly:

```c
/* the game's space characters: material 0 (no glyph), zero height, drawn as 1/16 px tall quads
   that the rasterizer turns into 1 px lines (docs/TEXT_SPACE_LINES.md) - collapse them */
if (c == C_TEXT && g_ui[i].mat == 0 && g_cfgHideSpaceQuads) {
    for (k = 0; k < n; k++) { e[k*8] = e[0]; e[k*8+1] = e[1]; }
    continue;
}
```

Also in the release path (`!g_cfgLog`), where only `AddTri` buffers are tracked when the layout is on: the text buffers are recorded there too (`ui_record`), so the same loop covers both. With the layout off and no log (`g_uiOn` = 0) the proxy does not see the buffers; that case keeps the game's behaviour (acceptable: `Layout=0` is "the game as it was"). *To check when implementing:* whether to also apply it with `Layout=0`; it would need the buffers recorded in that mode.

### 4.2 Switch

`[FontFixes] HideSpaceQuads=1` (default on; "All fonts" group since 2026-12-07; in `[Fixes]` 2026-12-05 to 2026-12-07 and `[Debug]` before that, neither read any more): `0` = the game's own drawing (the lines come back). `[Debug] Stock=1` sets it to 0 with the other enhancements, so reference screenshots stay those of the unmodified game.

### 4.3 Why this way

| Option | Verdict |
|---|---|
| **Collapse material-0 text quads in the proxy** | chosen: no game patch, applies to every screen at once, layout untouched, trivially reversible (switch) |
| Patch the layout so spaces are not passed to add glyph | rejected: a code patch in the game for a cosmetic issue; the space's advance must stay |
| Give the space record a height or texture | wrong direction: it would draw something |
| Per-place font copy for the map text | does not address it (size only) |
| Skip the material-0 `AddTri` call | rejected: the game wrote the vertices already and commits a count; changing the call sequence is riskier than emptying the triangles |

### 4.4 Tests to add

- Replay test "space quads", from capture 24 of session 14812: a material-0 text buffer (the 6 quads of batch 32) and a material-`0x50` buffer; after the flush every material-0 triangle has zero area, the `0x50` glyphs are unchanged (positions and texels), with `HideSpaceQuads=0` the material-0 quads are unchanged. Mutation: without the rule the test fails.
- In game: the map description (inventory → map), a long item description, the journal (wrapped text), options; F11 on each; `Log=1` frame capture shows the material-0 batches collapsed (all corners equal).

### 4.5 Risks

- **A legitimate textured glyph with material 0:** none exists (material 0 means "no glyph" in all 16 fonts; text_decode's tables list 2,700 glyph rectangles, all on `0x4E`-`0x51`).
- **Decoding/log:** the debug log decodes glyphs from texels; material-0 quads decode to `?` today and are not text, so nothing is lost.
- **Hover/tooltip rules** read glyph positions for tooltips (`in_tip`); collapsing material-0 quads before those rules means a tooltip's text box no longer includes the space quads. They are inside the line anyway; check the tooltip replay tests still pass.

---

## 5. Implementation checklist (when approved)

1. `src/soulbringer_modern.c`: `g_cfgHideSpaceQuads` (default 1), read from `[FontFixes] HideSpaceQuads` (earlier `[Debug]`, then `[Fixes]`), forced 0 by `Stock=1`; harness stand-in in `tests/replay/harness.c`.
2. `src/ui_layout.inc`: the rule of 4.1.
3. `dist/SoulbringerModern.ini`: the switch with a comment in `[Debug]`; README settings block; `README.txt` troubleshooting order.
4. Test of 4.4; full replay suite.
5. Build, deploy to the test folder (both copies), in-game check (4.4), screenshots.
6. CHANGELOG, DEVLOG entry (pointing here), ROADMAP tick, this report's status line.

---

## 6. How to go back (regression plan)

Before the fix, the repository is at commit **`580f8d8`** ("Fix the player's own conversation portrait"), the last state checked in game (2026-11-30, test-folder DLL SHA-1 `8b0725b7…`).

If the fix causes a problem:

1. **Without rebuilding:** set `[FontFixes] HideSpaceQuads=0` in `SoulbringerModern.ini`. The proxy then leaves every text quad as the game drew it (the lines come back, nothing else changes). This is the first thing to try.
2. **Back to the previous DLL:** rebuild at the commit before the fix (`git checkout 580f8d8 -- src/` then `./build.sh`, or `git revert <fix commit>`), and deploy `build/D3d7Lib.dll` to the game folder and `data\Stealth\Render\` as usual (CLAUDE.md, "Testing on the user's PC").
3. **What to report** if something looks wrong with the fix: a screenshot (F11 with `Log=1`) and the session log; the frame capture shows each text batch's material and whether it was collapsed.

The fix touches only material-0 text buffers, so any problem with *letters* (wrong place, missing, garbled) after the fix points somewhere else.

---

## 7. Letter spacing at large sizes (follow-up question, not changed by the fix)

**Question (user):** will the fix also give letters appropriate spacing at any size? **No**: the space quads have no effect on where letters are placed. The spacing the user noticed when zooming in has these causes:

**How the game places letters** (TEXT_SCALING_PLAN section 3a, DEVLOG "Text layout code mapped"): after each glyph, `x += width + spacing + 1` (`0x433562`, the font's letter spacing `+0x2C`), or `x += width + spacing + kerning adjust` for pairs in the font's kerning table (`0x4333A4`). The text hook scales width, spacing and kerning adjusts by the text size; the constant `+1` of the unkerned path is code and is not scaled (it only applies to characters outside the kerning table, e.g. accented letters).

| Fonts | How they are redrawn | Spacing |
|---|---|---|
| journal `phil`, tooltips `hbut`, names/messages `mgrn`/`mred`, menus/conversations `magc` | **own cells**: new glyph cells sized for the face, natural advance widths, letter spacing and kerning set to 0 (HD_FONTS_PLAN step 5) | natural at any size |
| interface `16xY`/`16xB`/`16xX` (options, stats, inventory numbers, HUD move labels, **item and map descriptions**), combat numbers `numr`/`numg`, credits `cred` | drawn **into the original glyph rectangles** (Montserrat ExtraBold / Soulbringer Credits in the game's pixel-font boxes) | the old pixel font's widths, scaled: Montserrat's shapes do not match them, so some letter pairs sit tight and others leave gaps, and enlarging scales the unevenness |

Minor, all fonts: at sizes that are not whole multiples (e.g. 250 %) widths and offsets round to whole pixels, giving ±1 px differences between gaps.

**Proposed (not started):** own cells and natural widths for the interface fonts (ROADMAP 0.2, "Interface font: own metrics (tighter spacing) if the original advances look too wide"), the same mechanism as the journal/tooltip/name/menu fonts; then possibly the numbers and credits. It needs a check of every place the interface font appears, since fixed panels (options rows, HUD slots) may fit differently with natural widths. Waiting for the user to say where the spacing was noticed (an F11 screenshot of the place).

**2026-12-07:** seen on the character screen ("100/100"), the inventory ("33/200") and the HUD move labels (sessions 19840); built as `[FontFixes] InterfaceSpacing` without new cells: the boxes are narrowed in place and letter pairs kerned (DEVLOG 2026-12-07, "interface font spacing").
