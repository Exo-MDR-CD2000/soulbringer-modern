# Text buffer overflow plan: long item descriptions drawn broken on wide screens

Draft, 2026-12-07 (the user asked for this draft for when they take this bug on). **Nothing built: build only when the user says so.** Separate from the letter spacing (`docs/TEXT_SPACING_PLAN.md`, section 4b has the first analysis).

## 1. Symptom

Screenshot `SBM_26492_001` (session 26492, 4K 16:9, the inventory's description of the letter from Andrus; `HideSpaceQuads=1` was still on then, which is not involved):

- The paragraph sits at the game's own x (lines start at about 2298, the game's value) and runs past the box's right frame (about 3290). It is not pillarboxed and not squeezed like the other text.
- Its punctuation (font page `0x51`) is drawn where the layout puts it, so dots and commas land away from their words ("YO;UR", "UNCL.E", dots before "EVENING", commas before "ROADS").
- A second copy of the title "NOTE FROM ANDRUS" and the "WE" of "WELCOME" appear in the middle column.
- The user reports that the same description looks normal at lower resolutions (see Q1).

## 2. Cause (from frame capture 19 of session 26492)

- The frame sends 37 text batches of page `0x50` (24 + 36 x 60 = 2,184 vertices), 9 space batches and 2 batches of page `0x51`, all before a single `RenderAllBuffers`.
- Our layout only changes x. Yet at our flush, four batches (calls 52-58, the paragraph's first 204 vertices) have **different y values** from the ones the game gave: 902-1013 became 362-603, which are the title's rows.
- So the renderer's vertex buffer for that material **filled up (at roughly 2,000 vertices)**. The renderer then drew it itself in the middle of the frame and **started again at the beginning of the buffer**, so the last batches (the title, "WE") were written over the first ones.

What follows from that:

1. What the internal flush drew never went through our layout. So the paragraph is at the game's positions, while the punctuation, which sits in another buffer, was moved: hence the stray dots.
2. Our recorded pointers for the first batches now point at the last batches' vertices. Those glyphs are moved a second time: the duplicated title and "WE".
3. The unmodified game overflows the same way without harm, because nothing changes the vertices after `AddTri`. With the layout off (4:3, `Layout=0`, `Stock=1`) the description is drawn correctly.

Any long text can trigger it: long descriptions, journal pages, conversations, the credits. The larger the text size, the more glyphs per batch, but the vertex count per glyph is the same (6).

## 3. What we need to know first (phase 0)

- **Q1: why it looks normal at lower resolutions.** The vertex count does not depend on the resolution. Possible reasons:
  - the lower resolution was 4:3, where the layout does nothing;
  - another text size, so fewer lines and glyphs (the `[Text]` sizes);
  - a capacity in bytes or by screen area, not by vertex count.

  To check: the same description at 1920x1080 16:9 with `Log=1` and `FrameCapture=1`, F11, and compare that capture's batch counts with capture 19.
- **Q2: the capacity.** From `D3d7Lib_orig.dll`'s `AddTri`:
  - the buffer size per bucket and material;
  - the condition that makes it draw early;
  - whether it always restarts at the buffer's start;
  - whether other buckets (world, HUD) can overflow too.

  Static reading first (as for `RENDERER_API.md`), then a logged run.
- **Q3: can we see it happen?** One of these signs, logged under `Log=1`:
  - a returned vertex pointer that goes back to an earlier pointer of the same buffer in the same frame (pointer wrap);
  - a `DrawPrimitive` call from inside `AddTri`, seen with the `renderlog` tool (`tools/renderlog/`).
- **Q4: do other screens hit it?** Run the log over a session with the journal, long conversations and the credits.

## 4. Fix directions (to choose after phase 0)

- **A. Flush our layout first (preferred).** Keep a running vertex count per bucket and material from our `AddTri` hook. Before an `AddTri` that would go past the capacity, run `ui_flush` on the pending buffers, so they are already placed when the renderer draws them early. The game's draw order stays the same. This needs the capacity (Q2) to be exact or slightly underestimated.
- **B. Never move a buffer twice (guard, needed with A too).** When a returned pointer goes back inside a buffer we already recorded in this frame, drop the older records for that range. Then the overwritten glyphs are not moved twice. This alone removes the duplicated title, but the paragraph would still sit at the game's x.
- **C. Split the game's text calls (fallback).** Call `RenderAllBuffers` ourselves before the overflow. This changes the draw order and may break blending, so we avoid it unless A is impossible.

## 5. Setting, code and removal

- `[Fixes] TextBufferFlush` (experimental), default 1 once it has been tested in game, and off with `Stock`. Its own file `src/text_buffer.inc`, included by `ui_layout.inc` and shared with the replay harness.
- Removal: delete the file, its `#include` and calls, its `g_cfg` in `soulbringer_modern.c` and the harness, its ini/SETTINGS/README lines and the stock-test entry.
- Log lines (`Log=1` only): `text buffer:` with the bucket, the material, the count at the overflow and what was done.

## 6. Tests

- Replay: a recorded frame shaped like capture 19 (37 page-`0x50` batches plus a pointer wrap) in which every glyph is moved once and only once, and with the setting at 0 the drawing is the same as today. Plus a mutation (the guard switched off) that must fail.
- In game: the letter from Andrus at 4K (compare with `SBM_26492_001`), at 1080p, and a long journal page. Check that the HUD and other menus do not change.

## 7. How it relates to text spacing

- The paragraph must first be placed (pillarboxed and squeezed) like the rest of the description. Only then can its letter spacing be fixed. Wrapped text is phase 1b of `TEXT_SPACING_PLAN.md`: the game would have to wrap it to a narrower width.
- The description box's scroll bar (sprites `0x62`/`0x4D` at its right edge) moves with the box today and is not involved. A narrower wrap in phase 1b must keep the text left of it.

## 8. Status

| Step | Status |
|---|---|
| Analysis from capture 19 | done 2026-12-06 |
| This draft | done 2026-12-07 |
| Phase 0 (Q1-Q4) | not started |
| Fix (A + B), setting, tests | not started |
