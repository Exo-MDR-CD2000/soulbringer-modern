# Text spacing plan: letters squeezed on menu screens and the HUD

Written 2026-12-06 (user's request; branch `text-spacing`). Status (2026-12-07): **phase 0 built (log only) and checked in game (session 8392); phase 1 (`[FontFixes] WideTextLines`, one-line text anchored at its box's centre) built, on by default and checked in game (sessions 12208, 13816: labels, the save list and the copyright line right).** Wrapped paragraphs (phase 1b) to decide; the broken long item descriptions are a separate bug (section 4b, `docs/TEXT_BUFFER_OVERFLOW_PLAN.md`).

Related: [TEXT_FONT_SPACING.md](TEXT_FONT_SPACING.md) (`[FontFixes] NamesTooltipsSpacing`: the gaps between letters of the text font, a separate fix), [TEXT_SCALING_PLAN.md](TEXT_SCALING_PLAN.md) (section 3a, the layout code), [TEXT_SPACE_LINES.md](TEXT_SPACE_LINES.md) (section 7, the interface font's widths), [HD_FONTS_PLAN.md](HD_FONTS_PLAN.md), DEVLOG 2026-12-06 "text spacing".

## 1. Symptom

User (2026-12-06): text spacing and alignment look off, most on the HUD (action-column labels, bar), the inventory, the character screen and similar screens. Test-folder settings: `Size=200`, `Character=250`, `HudLabels=250`, `Options=300`, `[Fonts] All=Sharp`.

## 2. Cause (ours, not the game's)

`ui_flush` (`src/ui_layout.inc`) moves every text quad **rigidly by the mapping of its own centre** (`ui_place`, `rigid = c == C_TEXT ...`). The mappings that pillarbox menus (`map_center`) and move the HUD (`map_right`) have slope `g_s / g_sx` = 4.5 / 6 = **0.75** at 16:9. So letter and word distances shrink to 75 % while every letter keeps its size: neighbouring letter cells overlap by a quarter of their width.

Measured (4K):

| Text | Evidence | Game layout | Drawn today |
|---|---|---|---|
| "STRENGTH" (character screen, 16xY, 250 %) | session 14076 capture 18, `SBM_14076_001` | cells S23 t20 r20 e18 n20 g23 t20 h19, advance = cell width (no gap); run 163 px | pitch x0.75: cells overlap 5-6 px; run 127.5 px predicted, ink 707..830 = 123 px measured |
| "BASH" (HUD column, 16xB, 250 %) | session 17788 capture 15, `SBM_17788_001` | advance = cell + 3 px | cells overlap 2.75-3.5 px |
| "ENCUMBRANCE 104/200", "HIT POINTS", "9/9" | `SBM_14076_003`, `_001` | | letters touch |

Affected: all text the layout maps glyph by glyph: every pillarboxed menu screen (`layout MG` in captures: inventory, character, options, main menu `magc`, save list, journal, map) and HUD text (`layout RG`: column labels, the enemy name). Not affected: cursor tooltips (box and text moved and scaled as one piece, `tip_apply`) and world text (not mapped). `HideSpaceQuads` is unrelated (space quads carry no ink; the pitch is lost on the visible letters).

Secondary (known, TEXT_SPACE_LINES section 7): the interface font (16xY/16xB/16xX) is Montserrat in the old pixel font's rectangles, so its widths are uneven. It shows more once the pitch is right.

Alignment (measured, small): labels sit 2-5 px above their box's middle; centred HUD labels 6-9 px left of centre ("BASH" ink centre 3601.5, box 3608).

## 3. Design of the fix (`[FontFixes] WideTextLines`, phase 1 built 2026-12-07 for one-line text)

Keep the game's pitch and move each one-line text block as one piece, anchored at its text rect's centre (first designed at the alignment edge; changed after session 8392, section 4a):

    X = map(A) + (x - A),   A = (text rect left + right) / 2

Built: the add-glyph hook notes each glyph (top-left corner, height) with its text object in a per-frame hash (`ts_note`, cleared at `EndScene` by `ts_frame_end`); `ui_flush` looks each text quad up by its top-left corner (`ts_place`). Wrapped text, unlinked glyphs and other mappings keep today's placement.

Changed after session 12208 (section 4c):
- An object is one line when the vertical extents of its full-size glyphs (at least half the tallest) overlap. The first rule (all tops within half the tallest glyph) took lines with a full stop or comma for wrapped text. A second rule (all glyphs overlap) still failed on the copyright line, whose small (c) sign sits above the full stop (session 13816).
- One line wider than a third of the screen is a one-line paragraph and is kept as today.
- A = the rect's left (right) edge when another text object of the frame shares that edge (a list), otherwise its centre.

Text object (DEVLOG 2026-11-21): text rect on screen `+0x2C..+0x38`, alignment `+0x1C0`, string at `+0`. The add-glyph hook (`tx_glyph`) reaches the text object through draw word `0x432820`'s frame (`[ebp-0x10]`, return address `0x432D44`), as the place log does. Glyphs from other code (edit fields, lists: `0x442E94`, `0x446380`, `0x446C70`) have no record and keep today's placement. Space quads (with `HideSpaceQuads=0`) move with their block.

Effect: words a third wider than today at the same `[Text]` size (the size the user set, at the game's pitch). Boxes map at 2880/1024 = 2.81x the original art, so text fits where it filled its box in the original up to about 281 %; Options at 300 % may run past slot frames (check).

Setting: `[FontFixes] WideTextLines=1` (default after it is checked in game), off with `Stock=1`; its own file (`src/text_spacing.inc`), removable (the file, its `#include`, the `ts_*` calls in `ui_layout.inc` and `tx_glyph`, the `g_cfg` and harness stand-in).

## 4. Phases

| Phase | What | Status |
|---|---|---|
| 0 | **Log only** (`Log=1`, needs the text hook): per text object, one `text spacing:` line the first time it is drawn with that string, rectangle and alignment, and again in every frame capture: rect, alignment, menu/HUD, glyph count, the game's x extent, today's, the letter pitch factor, the fix's extent and its anchor; per capture flush a count of text quads linked / not linked. Replay test "text spacing log" (Strength, Bash; mutation-checked) | **built 2026-12-06**, `D3d7Lib.dll` SHA-1 `ab8fca4cbc2a` in the test folder |
| 0 check | One session: character screen, inventory, options, main menu, journal, a gameplay HUD with a column label, F11 on each. Check: rects and alignments plausible, nearly every menu/HUD text quad linked, the fix's extents inside their boxes | **done 2026-12-06, session 8392** (section 4a): design changed |
| 1 | `[FontFixes] WideTextLines` for **one-line text**: anchor = the text rect's **centre**; wrapped text and unlinked glyphs as today; records looked up by a hash instead of the log's linear scan; test with the capture numbers and a mutation | **built 2026-12-07** (default 1, Stock off; replay "text spacing" with a two-line object and WideTextLines=0, mutation-checked); played 2026-12-07 (session 12208, section 4c: labels right; three faults fixed: punctuation, one-line paragraphs, lists); second check 2026-12-07 (session 13816, section 4d: save list right; copyright-line fix); copyright line right (ROADMAP, 2026-12-07); later builds add the other text fixes (DEVLOG 2026-12-07), installed `D3d7Lib.dll` SHA-1 `07d983c9a11f` |
| 1b | Wrapped paragraphs (journal entries, item descriptions): the game wraps them at its full game-space width, a third wider than the mapped page, so they cannot simply be moved; option: narrow the wrap width game-side (draw paragraph `0x432094`, text rect `+0x34`) to 0.75 of it on mapped screens, then move as in phase 1; risk: more lines than a fixed box holds (cut) | item descriptions built 2026-12-07 (`DescriptionSpacing`); **journal built 2026-12-16** (`JournalSpacing`, `src/journal_text.inc`; DEVLOG), not yet seen in game |
| 2 | Own cells for the interface font (natural widths; ROADMAP 0.2 item), its own setting | after phase 1 is seen |
| 3 | Optional: centre by ink, if the 6-9 px offset of centred HUD labels still shows | if needed |

## 4a. Phase 0 results (session 8392, 2026-12-06, 13 screenshots: main menu, options, save list, gameplay HUD, inventory, letter description, character screen, journal)

- **Linking works:** every text quad of the main menu, options, save list, HUD, inventory, character screen and journal is linked to its text object (0 not linked in those captures). Not linked: the item description panel (`SBM_8392_008`, the letter: 16 linked, 234 not); its paragraph is drawn by another path (not draw word `0x432820`), so phase 1 leaves it as today.
- **Boxes equal their text:** 93 of 94 logged one-line labels have a text rect exactly as wide as their letters (`Strength` rect 302..466, letters 302..465; `Bash` 3479..3565; `Always Run` 1406..1652). The alignment field is mostly "left" (296 menu, 63 HUD lines) and "centre" for the main menu buttons (65), but with a fitted box it changes nothing: **the screen code centres or places the box itself.** Anchoring at the rect's left edge, as first designed, would move centred labels off centre (`Strength` 20 px right: 706..870 instead of about 686..850). **Anchor = the rect's centre** keeps each label where the game centred it (today's run centre 767.4, the fix's 768.0). For a label placed by its left edge ("ENCUMBRANCE" at the bar's start) the left edge moves left by an eighth of its width (26 px), still on the bar.
- **Wrapped text fills its box:** the journal entry "The Ferryman - Allis Ham - told me to ..." has a rect 2166 px wide (game space) filled to 2155; drawn today 1002..2623 (squeezed into the mapped box), at the game's pitch it would need 2155 px: 1005..3160 anchored left, 740..2895 anchored at the centre, past the page either way. So wrapped paragraphs need a narrower wrap (phase 1b), not just moving.

## 4c. Phase 1 results (session 12208, 2026-12-07, 22 screenshots: HUD and its tooltips, inventory and item descriptions, character screen, journal, options, quit dialog)

- **Looks right** (user's screenshots): HUD column labels (`CUT`, `CUT LOW`, `COMBO`), character screen labels and values, inventory `ENCUMBRANCE`, the inventory title box ("LETTER FROM COMORO"), journal titles, options labels and values, the quit dialog. The log has 556 objects moved as one line and 12 kept; with `HideSpaceQuads=0` the space quads move with their line.
- **Unchanged, as planned:** the item description text (drawn by other code: 13-28 quads linked, 69-337 not) and wrapped journal paragraphs. The letter from Andrus is still broken (`SBM_12208_012`): that is the buffer overflow, `TEXT_BUFFER_OVERFLOW_PLAN.md`. Cursor tooltips were never squeezed (not moved by the layout).
- **Three faults found in the log, fixed the same day** (build `4592e3c53468`):
  1. The copyright line ("? Copyright 2000 Infogrames…", 43 glyphs on one line) and a one-line journal entry counted as wrapped: a full stop's or comma's top sits 20 px below a capital's, more than half the tallest glyph. Now one line = the glyphs' vertical extents overlap.
  2. That journal entry ("The Ferryman, Allis Ham, has asked…", 2008 px) would run past its page at the game's pitch: anchored at its centre, it spans 754..2762, but the page starts at about 960. One line wider than a third of the screen is now kept as today (labels are at most 513 px; the copyright line, 1155 px, still moves).
  3. The save list's names share their left edge (rect x 964). Centring each one would move their left edges left by an eighth of their widths (49-64 px), so the list would no longer line up. Now a text that shares its left (right) edge with another text object in the frame is anchored at that edge.

## 4d. Second check (session 13816, 2026-12-07, 14 screenshots: main menu, options, save list, area title, HUD, inventory, item descriptions, character screen, journal)

- **Right:** the save list (names, "Level" and dates each lined up on their shared left edge, `anchor left edge (a list)` in the log), main menu buttons, options, area title "North Forest Shack", HUD column, inventory, character screen, journal titles.
- **Still squeezed: the copyright line** at the bottom right of the main menu, logged `kept: wrapped text`. The text decode shows one line 57 px tall with the full stop's top at y 2099. The (c) sign is small and high, so its bottom lies above the stop's top, and the all-glyphs overlap test failed. Fixed: only full-size glyphs (at least half the tallest) take part in the test. Build `3f7193125607`, not yet seen in game.
- Unchanged as planned: item description text, wrapped journal paragraphs, the letter from Andrus (overflow).
- **Session 27272:** the copyright line is now moved as one line (`3f7193125607` works). The user found the © very small. It is the same size as before; the even spacing only makes it stand out. Cause: Soulbringer Uncial's © is a raised, lowercase-height sign (16 x 16 px next to a 29 px "C" at 4K), while the game's `magc.fnt` draws it 9 x 9 texels like "C". Fixed in the font file (DEVLOG 2026-12-07, "copyright sign").

## 4b. The broken item description (session 26492, `SBM_26492_001`, the letter from Andrus): a separate bug

Its own plan since 2026-12-07: [`TEXT_BUFFER_OVERFLOW_PLAN.md`](TEXT_BUFFER_OVERFLOW_PLAN.md) (draft; nothing built).

Not the spacing. What the screenshot shows: the paragraph sits at the game's own unmoved x (lines from 2298, the game's value, running past the box's right frame at about 3290) and is not squeezed; its punctuation (page `0x51`) is drawn where the layout moves it (dots before "EVENING", commas before "ROADS", stray dots inside "YO;UR", "UNCL.E"); a second copy of the title "NOTE FROM ANDRUS" and the "WE" of "WELCOME" land in the middle column.

Cause, from capture 19: the frame sends 37 text batches of page `0x50` (24 + 36 x 60 = 2184 vertices) plus 9 space batches and 2 of page `0x51`, all before one `RenderAllBuffers`. Our layout only changes x, yet four batches (calls 52-58, the paragraph's first 204 vertices) have **different y values at our flush** than when the game handed them over (902-1013 became 362-603, the title's rows). So the renderer's text buffer for that page **filled up (at roughly 2000 vertices), the renderer drew it itself in the middle of the frame and started again at the beginning**, writing the last batches (title, "WE") over the first ones. Consequences:

1. Everything drawn by that internal flush never went through our layout: the paragraph at game positions (not pillarboxed), while the separately buffered punctuation was moved: hence the stray dots.
2. Our recorded pointers for the first batches now point at the last batches' vertices, so those glyphs are moved twice: the duplicated title and the "WE".

The original game had the same overflow but no harm (nothing re-placed the vertices). Any long text can trigger it (long descriptions, journal pages, conversations). Fix direction (its own work, not text spacing): know the renderer's per-buffer capacity (from `D3d7Lib_orig.dll`'s `AddTri`), keep a running count per bucket and material, and run our layout on the pending buffers before an `AddTri` that would make the renderer flush; also detect a returned pointer that goes back to an earlier one in the same frame (log, and never move a buffer twice). Its own setting (`[Fixes]`), removable. After that fix the paragraph is squeezed and fits its box like the journal; its letter spacing then belongs to phase 1b. The scroll bar (sprites `0x62`/`0x4D` at the box's right edge) is moved with the box today and is not involved.

## 4e. Text entries and HUD slot labels (2026-12-17/18, sessions 14160-24432, the combo screen)

- **Text entry boxes** (made by `0x674ED0`, drawn by `0x442E90` one letter at a time and the cursor '|', not by draw word `0x432820`): the combo's name while it is renamed, and a typed save name. They were left out (no text object), so their letters were moved each by its own centre and touched. Now noted as one line under the box (rect at box +0x824..+0x830), anchored 7 px (at 4K) left of the box's start, the cursor with it; the vertical middle from the letters only, so it holds still while the cursor blinks.
- **Fit to the box:** an entry or a HUD column label (the font copies of `0x41E939`/`0x41E960` moves, `0x41E9D0`/`0x41E9A8`/`0x41EA06` combo names; a slot 80 canvas units wide) longer than its room: places scale by s from the anchor, letters by s^0.75 about their centres, the gaps close the rest (16 x "M": about 0.76 / 0.81). The user chose this over plain shrinking (letters looked small) and over closing only the gaps (letters touched).
- **HUD slot labels centred** on their slots: 8 px right; moves 7 px down, combo names 2 px down (4K, scaled by the height; measured in sessions 23348 and 9348). They are never taken as a tooltip's text (under the combo name's tooltip the label grew with it).
- Not covered: 4:3 screens (no mapping); with font places off the HUD labels are not recognised.

## 5. Risks

- A text rect that is not where the visible box is (a rect wider than its art): the anchor is still the game's own, so the text lands where the game would put it at its own pitch; the log shows it first.
- Glyph notes from one frame matched against the flush of the same frame only (reset at the first note after `EndFrame`); a glyph laid out in one frame and flushed in the next would not be linked (the log's counts show it).
- Text wider than its mapped box at high sizes (section 3).
