# Text font spacing: uneven letter gaps in tooltips, place names, names and messages

Written 2026-12-07 (user's request; branch `text-spacing`). Status: **built as `[FontFixes] NamesTooltipsSpacing` (experimental, on by default, Stock off), checked in game twice (sessions 15544, 2960); kept as it is (user, 2026-12-07).** Further tuning is possible (section 7) but not planned.

Related: [HD_FONTS_PLAN.md](HD_FONTS_PLAN.md) (own metrics, step 5), [TEXT_SPACING_PLAN.md](TEXT_SPACING_PLAN.md) (`[FontFixes] WideTextLines`, a different problem: whole lines squeezed on wide screens), [TEXT_SCALING_PLAN.md](TEXT_SCALING_PLAN.md) section 3a (the pen advance and kerning). Code: `src/text_font_spacing.inc`. DEVLOG 2026-12-07: "text font spacing", "TextFontSpacing in game", "TextFontSpacing second check".

## 1. Symptom

User (2026-12-07): the text that names the area on the loading screen ("North Forest Shack", "The Eastern River") has uneven letter spacing. It is drawn in hbut, the tooltip font. Tooltips (hbut) and the names and messages under the cursor (mgrn, mred) use the same letters. Since 2026-11-26 all three are drawn from the bundled Soulbringer Text, the user's upscaled outline version of the game's own font.

Test-folder settings: `[Text] PlaceNames=350`, `Tooltips=300`, `Names=200`, `Messages=300`, 4K (3840 x 2160).

## 2. Findings

### 2.1 Not the line layout

`[FontFixes] WideTextLines` had just been built for the same screens, so it was checked first. In sessions 16584, 16496 and 15528 the area name is linked whole and moved as one line (`text spacing: "North Forest Shack" ... 16 glyph(s) ... moved as one line`). Frame capture 3 of 15528 lists the glyph quads. Each letter's box starts exactly where the one before ends, and there are 12 px between words. These are the game's own pen positions, so the gaps come from the letter cells.

The jumbled "N o th ForestS ack" in SBM_12932_003 was a different, earlier bug. EvenLetterHeights moved glyph tops so that WideTextLines lost them; it was fixed in session 16584 (DEVLOG "TextBaseline still jumbled").

### 2.2 Measured

The measure is SBM_13816_004, cropped to x 1730-2110, rows 1830-1875. Columns with any pixel brighter than 90 are counted as ink, giving these ink runs:

- "Nort" was one run (N, o, r, t touching), and "ck" was one run.
- Other neighbouring letters were 1-3 px apart.
- Word spaces were 12-14 px.

### 2.3 Cause: two parts

1. **Rounding (ours).** Own metrics (`fpg_new_cells`, `src/font_pages.inc`) make each letter's cell its face advance rounded to whole original texels: `w = (adv + k/2) / k`. The text hook then scales the width (`tx_mul`).
   - At 350 % one texel is 3.5 screen px, so each letter can land up to 1.75 px from where the face puts it.
   - Its ink is centred in the rounded cell (`left = ox + (w*k - adv)/2`).
   - The scaled widths in capture 3 show it: 39, 21, 14, 25, 18 px. Those are 11, 6, 4, 7 and 5 texels x 3.5, rounded.
2. **The face's own spacing.** Soulbringer Text sets its letters very close. A FreeType simulation of the exact advances (em 51 px, k = 4, scale 3.5) still has pairs from -1 to +0.5 px apart by ink box. So removing the rounding alone would leave some pairs touching and others apart.

The game's pen rule (TEXT_SCALING_PLAN 3a): `x += width + letter spacing + kerning adjust` for a pair in the font's kerning table, else `+ 1` instead of the adjust. Own fonts have letter spacing 0 and every adjust 0 (`fpg_convert`), so letters abut cell to cell.

## 3. Options (mockup)

`tools/text_spacing_mockup.py <SoulbringerText-Regular.ttf> <outdir>` renders six lines at 350 % on 4K ("North Forest Shack", "The Eastern River", "Madrigal Inn", "Inventory screen", "Character screen", "Place in Backpack"). It uses FreeType (Pillow), not GDI, and draws **no outline**:

| Option | What | Look |
|---|---|---|
| A, now | cells rounded to whole texels, pens on whole pixels | uneven: "sc-reen", "Mad-rigal", "Fo-rest" |
| B, the face's advances | exact advances, unrounded | a little more regular; "rt", "th", "re" still touch |
| **C, even by ink** | each pair placed so its nearest ink is 3 screen px apart (rows within 3 px up and down), at most 4 px from the face's advance | the most even ("Eastern", "Forest", "Backpack") |

**User's choice (2026-12-07): C.**

## 4. The fix as built (`src/text_font_spacing.inc`)

- **Fonts:** hbut, mgrn and mred, when drawn into own cells. magc keeps its own pair table (`[FontFixes] MenuSpacing`). phil (the journal) is not changed.
- **At layout time:** `tfs_build` runs from `fpg_own_layout` right after a font's cells are made. It uses the same em, cells and GDI face as the redraw.
  - Each ASCII letter (33-126) gets its ink rows (`fo_ink` on `fr_glyph`, coverage >= 128 of 255).
  - Each pair (a, b) gets the pen distance at which the two letters' nearest fill is `tfs_gap` page px apart (`tfs_pair`). It compares a's right edge in each row with b's left edge in that row and up to k rows above and below, to catch diagonal neighbours.
  - The distance is limited to the face's own pen distance ± `TFS_MAXD` = k + k/8 (4 page px at k = 4). The face's own distance is `adv(a) + (left(a) - ox(a)) - (left(b) - ox(b))`. With no rows in common (for example "T.") the face's distance is kept.
  - The result is a table of 94 x 94 distances in page px per font.
- **Room between letters:** `tfs_gap(k, edge)` = max(7k/8, 2 x outline). With k = 4 the outline is 2 page px (`fpg_edge_px`: hbut (k+1)/2, mgrn/mred k/2), so the room is 4 page px, about 3.5 screen px at 350 %, and the two outlines just meet. The redraw's styles read the same `fpg_edge_px`, so the two cannot drift apart.
- **After scaling:** `tx_scaled_hook` = `tfs_scaled` runs after every `tx_scale_font` that keeps the font: scaled now, found scaled already, or 100 %. It sets each listed letter pair's kerning adjust to `round(distance x pct / (100 k)) - scaled width of a`, exact to the screen pixel at every text size.
  - The values are absolute, so a reload or a second call gives the same table.
  - The word measure (`0x4345A4`) and the draw (`0x432820`) read the same table, so wrapping, tooltip boxes and auto-fit follow.
- **Kerning tables:** the .fnt files hold about 104 KB of kerning after the 202 records. The loaded font objects list the **2704 letter pairs** (A-Z, a-z, 52 x 52). Pairs with digits, marks or spaces are not in the table and keep `+ 1`.
- **Only with the text hook** (some text size not 100 %), as the other own-metrics fonts.
- **Log** (`Log=1`):
  - At layout: `text font spacing: <font>: 8836 letter pair(s) spaced by their ink (fills 4 page px apart at 4x, so outlines of 2 px meet; at most 4 px from the face's advance): <moved> moved, <n> at the limit`.
  - Then, once per font and scale: `text font spacing: <font> at <pct>%: 2704 letter pair(s) kerned to the screen pixel`.

## 5. In-game checks

All three are measured on "North Forest Shack". Separate letters are counted as connected ink brighter than 90 (8-connected), in rows 1826-1880. Gaps are the nearest-pixel distance between neighbouring letters.

| Session | Build (SHA-1) | Room | Letters apart | Width | Gaps |
|---|---|---|---|---|---|
| 13816 | before the fix | — | 13 of 16 | 350 px | 1-4 px (mean 2.3, sd 1.2) |
| 15544 | first, `f1f515f09b25` | 3 page px | 10 of 16 | 336 px | 1-3.5 px (mean 1.8, sd 1.0) |
| **2960** | second, `04ef1c1c5d82` | 4 page px | **14 of 16** | 348 px | 1-4.4 px (mean 2.1, sd 1.2) |

- **15544:** every letter was in place and the line looked more regular. But more pairs touched ("rt", "Sh", "ck"). hbut is drawn with a 2 page px outline (colour `606048`), and the first build measured only the fill. With 3 px between fills, the two outlines overlapped by 1 px and merged. The mockup had no outline. Fix: the room became `tfs_gap` (section 4).
- **2960** (screenshots 001-013): the loading screen and the tooltips "Inventory screen", "Compass", "Character screen", "Ring", "Scroll" and "Apple" all read cleanly, with no merged outlines. Inventory, character screen and journal look as before. Log as expected:
  - 7352 pairs moved, 1728 at the limit.
  - Kerned at hbut 350/300/250, mgrn 300/200, mred 300.
- **Per pair in 2960:**
  - Still touching: N-o, e-s.
  - 1 px apart: s-t, h-a, a-c.
  - 1.2-2 px: o-r, F-o, c-k, t-h.
  - 3 px: r-t.
  - Widest: r-e 4.4, S-h 4.0.
  - Words: 12-14 px.
- **User (2026-12-07): kept as it is.**

## 6. Known limits

- **The gaps are not fully even** (sd 1.2 px in 2960, about the same as before; but fewer letters touch). There are two reasons:
  - The fill is measured at coverage >= 128. The soft edge and the bilinear scaling of the page (0.875 screen px per page px at 350 %) add about 1 px per side on screen, so tight pairs come out closer than the 3.5 px aimed for.
  - Pairs whose face spacing differs from the target by more than 4 page px are held at the limit: 1728 of 8836 in 2960, and r-e and S-h stay wide.
- **Distances are whole page px** (0.875 screen px at 350 %). Adjusts are rounded to the screen pixel per pair, so a long line can drift by a pixel or two from the sum of the distances.
- **Only letter pairs:** digits, marks and spaces keep the rounded cells (the loaded kerning tables list only A-Z, a-z).
- **Not seen yet:** names and messages in mgrn/mred at 200/300 (the log shows them kerned); a non-4K screen; other text sizes than the user's.

## 7. Possible tuning (not built; the user kept the result)

1. **Measure the visible edge:** count ink from a lower coverage (about 32 instead of 128) in `tfs_build`. Each letter is then about a page px wider per side, and tight pairs open by about a pixel. Low risk: only the measure changes.
2. **A wider limit:** ± 6 page px instead of 4, so pairs like r-e and S-h can close. More risk for unusual pairs (open shapes, "T" before a low letter).
3. **phil (the journal):** same face; not included, because wrapped paragraphs would wrap differently.

## 8. Tests

- **Font selftest** (`tests/fonts/test_font_pages.c selftest`):
  - `tfs_gap` (4 3 3 2: at least both outlines).
  - `tfs_pair` with synthetic bars (3 px of ink gives D = 18; the limit holds both ways; no rows in common keeps the face's distance; rows 2 and 4 below still count, within k).
  - `tfs_adjust` (-2 0 0 0 1).
  - Three mutations fail: only the same row, no upper limit, 0 instead of the face's distance.
- **Replay test "text font spacing"** (wiring):
  - `tfs_build` after the cells in `fpg_own_layout`.
  - `tx_scaled_hook` in all three paths of `tx_scale_font`, after the kerning is scaled.
  - The absolute adjust in `tfs_scaled`.
  - The shipped ini.
- **Stock test** lists the key as switched off.

## 9. To remove

Remove all of these:
- `src/text_font_spacing.inc` and its `#include` in `soulbringer_modern.c` and the font test.
- The `tfs_build` call and its forward declaration in `font_hd.inc`.
- `tx_scaled_hook` and its three calls in `text_scale.inc`.
- `g_cfgTextFontSpacing` (declaration, ini read, Stock).
- The ini, SETTINGS, README and `dist/README.txt` entries.
- The replay test and its Stock key.
- The selftest block.

`fpg_edge_px` can stay; the redraw uses it. `tools/text_spacing_mockup.py` is independent.
