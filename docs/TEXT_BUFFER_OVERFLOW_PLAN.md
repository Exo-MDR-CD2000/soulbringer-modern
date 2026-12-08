# Text buffer overflow plan: long item descriptions drawn broken on wide screens

Draft 2026-12-07, **built the same day as `[Fixes] LongText` and checked in game at 4K** (sessions 10296, 14124; section 8). Separate from the letter spacing (`docs/TEXT_SPACING_PLAN.md`, section 4b has the first analysis).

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

- **Q1: why it looks normal at lower resolutions.** Answered 2026-12-07: the description draws only the lines inside its scroll box, and at 4K the text is smaller against the box, so more glyphs are drawn (2184 vertices at 4K, 1992 at 1080p, limit 2000). The count is not independent of resolution. The vertex count does not depend on the resolution. Possible reasons:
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

## 4b. Measured (2026-12-07) and the choice, by memory cost

| Run | Text vertices on the Andrus letter (limit 2000) | Overflow |
|---|---|---|
| 4K, session 19844 | 2124 (Comoro letter 1434, all other screens under 800) | yes, only page `0x50` |
| 1080p, session 15128, same text sizes | 1506 (scrolled) | no |

The risk grows with resolution and shrinks with text size: smaller text against the box shows more glyphs. The renderer made 18 vertex buffers in the 1080p session (64 KB each at 2000 vertices).

- **Raise the size** (Initialise +0x28): about 18 x 32 bytes per extra vertex: 2500 = +0.3 MB, 3000 = +0.6 MB, 4000 = +1.1 MB, more if a busier area makes more buffers. Not a guarantee: a longer description, a smaller text size or a wider screen can still pass any fixed size.
- **A + B** (flush our layout just before the AddTri that would not fit; never move a buffer twice): no extra memory beyond a counter per (bucket, material) (the measuring table already shows the count is exact), and it works for any amount of text. The layout already runs at every `RenderAllBuffers` (several per frame), so one more flush point is the same kind of call. Preferred under the memory rule (user, 2026-12-07).

## 5. Setting, code and removal

**As built (2026-12-07):** `[Fixes] LongText` (default 1, off with `Stock`). Removal: `src/text_buffer.inc`, its `#include` in `ui_layout.inc`, the calls `tbf_guard` (ui_record), `tbf_before`/`tbf_pass_end`/`tbf_size` (hook_pre), `tbf_add` (ui_draw_quad, ui_draw_bars), `g_cfgTextBufferFlush` in the DLL and the harness, the ini/SETTINGS/README lines, the stock mapping and the replay test "long text". The measuring stays in `src/text_buffer_log.inc` (Log=1 only). The text below is the draft's.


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
| Phase 0 (Q1-Q4) | 2026-12-07: Q1 and Q2 answered statically (DEVLOG "text buffer overflow, phase 0": the game asks 2000 vertices per buffer; 1080p was 8 under it); measuring build (`src/text_buffer.inc`, Log=1); 4K run (session 19844): only the interface font page (material 50) overflows, peak 2124 on the Andrus letter, all else under 1434; 1080p run (session 15128, the 4K text sizes): peak 1506 on the Andrus letter (the large text needs the scroll bar, so fewer glyphs show), no overflow; the renderer made 18 vertex buffers of 2000 (1.1 MB). Section 4b has the choice |
| Fix (A + B), setting, tests | built 2026-12-07 as `[Fixes] LongText` (not `TextBufferFlush`: a player-facing name; `[Fixes]`, not `[FontFixes]`, because it is about the renderer's buffers, not a font), `src/text_buffer.inc`, replay "long text" with a simulated renderer buffer; deployed (SHA-1 `530c90a20699`); **checked in game at 4K** (session 10296: 261 early layout flushes, 0 records dropped, the Andrus letter whole) |
