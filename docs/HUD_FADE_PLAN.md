# HUD fade: plan

**Status (2026-12-06): plan only, nothing built.** The user's idea; build only when the user says so. Reviewed 2026-12-06 after the extended HUD and the HUD sharpness fixes (user: update the doc, build nothing): section 2b (what changed), U3 answered, U6 raised, U7 added, the design covers the quads we draw ourselves, phase 0 half done, risks reordered.

## 1. Goal

In gameplay, the HUD (bottom bar and right action column) turns partly see-through while the mouse is away from it, so more of the world shows. When the mouse moves over the HUD again it becomes fully solid, and it fades back out when the mouse leaves. Menus, conversations and the cursor are not affected.

**Second option (user, 2026-12-06): hide the HUD completely** while the mouse is away from it, instead of leaving it partly see-through; it comes back when the mouse moves to where the HUD is. Section 4b.

## 2. What we already know

- **Every HUD draw passes through the proxy before it reaches the screen.** Drawing is deferred: the game fills vertices after `AddTri`, and the renderer reads them only at `RenderAllBuffers` / `EndFrame` (RENDERER_API "Drawing model"). `ui_flush` (`src/ui_layout.inc`) already moves every HUD quad there, sorted by caller: `C_TILES` (`0x4B686A`, bar and column tiles), `C_SPRITE` (`0x4A9195`, ornaments, bulbs, cursor), `C_TEXT` (glyph batches), `C_HOVER` (`0x456ABD`, highlights), UI 3D models (`0x48EA4B`, rhw about 0.333), with the frame's evidence `g_fBar` / `g_fCol`.
- **Each vertex carries a colour with alpha.** Vertex format: `x, y, z, rhw, DWORD diffuse, DWORD specular, u, v` (32 bytes). The top byte of `diffuse` is alpha.
- **The renderer blends by default.** Its default state block sets `ALPHABLENDENABLE = TRUE`, `ALPHATESTENABLE = TRUE` with `ALPHAREF = 0`, and takes `SRCBLEND` / `DESTBLEND` from per-material tables (`0x1000BE80`…, `0x1000C680`…) (DEVLOG 2026-11-22, static reading of the renderer).
- **Vertex alpha has worked for us before.** The EAX notice (`src/eax_notice.inc`) draws one quad in the text bucket with `diffuse = alpha << 24 | 0xFFFFFF` and fades out over 0.6 s.
- **We know where the mouse is relative to the HUD.** `ui_hud_mouse` (`HudMouse`, on by default) keeps the real mouse position (`g_hmRX`, `g_hmRY`), and `ui_hud_aim` says which drawn HUD part it is over. Without `HudMouse`, or with `Hud=stretched`, the game's own cursor at `0x3559114` and the HUD rectangles give the same answer.
- **The HUD textures have 1-bit alpha** (A1R5G5B5, RENDERER_API "Textures"). Transparent texels stay transparent; vertex alpha would scale the rest.

## 2b. What changed since the plan was written (review, 2026-12-06)

- **Frame captures print vertex colours** (since the widescreen HUD's phase 0): every draw line ends in `uv … col <ARGB>`. In the sessions since (4272, 3368, 17788, 21928) **every HUD quad is `FF808080`**: alpha FF, colour grey 80 (the game's untinted value). Phase 0 (a) is done and U3 is answered.
- **The HUD's buckets are drawn differently.** The orb-top work (DEVLOG 2026-12-06 "orb tops: the cause is the sprites' smoothing") showed bucket 0 (tiles, `C_TILES`) is sampled unsmoothed and bucket 2 (sprites, `C_SPRITE`) smoothed: the buckets have their own state, so blending (U1/U2) must be checked per bucket, not once.
- **Part of the HUD is now drawn by the mod, not by the game**, at the end of `ui_flush`, after the per-quad loop:
  - `wh_emit` (`Hud=extended`): the whole wide bar and its gauge fills, from our slot `0xF3`;
  - `ot_emit` (`[Fixes] HudOrbTops`): the orb tops, in the bar's bucket;
  - `mo_emit` (`[Fixes] MenuHudOrbs`): the bar's orbs on the inventory and character screens (menu frames: never faded).
  `HudTexels` only changes texture coordinates (nothing to fade separately). A fade applied only "after a quad is placed" would leave the extended bar and the orb tops solid: section 4 now covers them.
- **The world is drawn under the HUD.** In session 21928 capture 5 (`Hud=right`, gameplay), 419 of 990 world draws reach under the column or the bar: there is something to show through. Whether it survives the draw order is U6/U7.
- **Hover:** `ui_hud_aim` and `HudMouse` (on by default) are unchanged and know the extended HUD's parts (its knot map), so "mouse over the HUD" works in every layout.

## 3. What we don't know yet

| # | Question | Why it matters | How to answer |
|---|---|---|---|
| U1 | Do the HUD's materials (tiles in bucket 0, sprites in bucket 2) blend with `SRCALPHA` / `INVSRCALPHA`, or are they drawn `ONE` / `ZERO`? | With `ONE` / `ZERO` vertex alpha changes nothing (or is only alpha-tested). | Phase 0: log the per-material blend values the renderer uses for the HUD's materials; Phase 1: a test fade. |
| U2 | Does the texture stage multiply texture alpha by vertex alpha (`ALPHAOP = MODULATE`, `ALPHAARG2 = DIFFUSE`)? | If the stage takes alpha from the texture only, vertex alpha is ignored. | Same as U1 (texture stage state). The EAX notice suggests yes for the text bucket. |
| U3 | What vertex colours does the game write into HUD quads today (always `FFFFFFFF`, or tinted, e.g. bulbs and highlights)? | The fade must scale the game's alpha, not overwrite it. | **Answered (2026-12-06):** `FF808080` on every HUD quad seen so far (captures' `col`). Still multiply, never replace: highlights and hover effects not yet checked. |
| U4 | How do the overlapping HUD layers look when each is faded on its own? | Lower layers show through upper ones (frame through orbs, icon through its slot), which may look patchy. | Phase 1 screenshots. |
| U7 | Do the layers of the extended bar (our bar and fills from `0xF3`, orb tops, compass, models, the unidentified `tpage89` sprite at the centre orb) fade evenly, given that ours are drawn at the end of the flush? | Pieces drawn by us and by the game may fade at different moments or stack differently. | Phase 1 with `Hud=extended`. |
| U5 | Can the UI 3D models (weapon icon, items in the column) be faded? | They are lit meshes drawn with depth; their material may not blend. | Phase 1, separately. |
| U6 | **The most important open question.** Does the screen draw the HUD before or after the world, and does the HUD write depth? | The game submits the HUD before the world in gameplay (CLAUDE.md "Safety rules"). If the renderer draws it in that order, a see-through HUD blends with black or the last frame instead of the world, and with depth writes on the world behind it is cut away: the simple design fails. | Phase 1: `HudFadeTest=50` screenshot (world visible through the HUD, or black/smear); phase 0 (b) can also log `ZWRITEENABLE` per bucket. |

## 4. Design (proposed)

- **Where:** in `ui_flush`, after a HUD quad is placed, its six `diffuse` alphas are multiplied by the current fade (`a' = a * fade / 255`), **and the same for the quads the mod draws itself at the end of the flush** (`wh_emit`, `ot_emit`; one helper used by all three, so a new emitter cannot forget it). Colours are changed as 32-bit words, never through floats (CLAUDE.md code rule: `FF808080` is a NaN as a float). Only gameplay frames (`g_mode == 0`), only HUD parts (bar and column evidence, the callers above), never the cursor, tooltips, cursor text, combat numbers, messages, the conversation screen or menus.
- **When:** "over the HUD" = the real mouse inside a drawn HUD part's rectangle (from `ui_hud_aim` / the placed rectangles), plus a small margin. The fade value moves towards its target over a set time (e.g. 0.2 s in, 0.4 s out), timed with `GetTickCount` at EndFrame (this game never calls FlipScene: use `g_endFrames`/ticks, not `g_frames`).
- **If U1/U2 say vertex alpha is ignored:** draw the HUD quads in a bucket/material that blends, or set the blend state for them only (`RenderStateSet`, restored afterwards). More work; decided after Phase 1.
- **If U6 shows the HUD drawn before the world:** the faded HUD has to be drawn after the world (its quads moved to a later bucket, or drawn again by us at EndFrame like the EAX notice) with depth writes off. Decided after Phase 1.
- **If U4 looks patchy:** option B, fade the finished HUD as one picture (draw the HUD into a texture of our own, then one faded quad). Much more work; only if the user wants it.

### 4b. Hiding the HUD completely (second option)

- **Doable, and simpler at its core than the partial fade.** A hidden HUD needs no blending: its quads can be collapsed to nothing in `ui_flush`, the way `HideSpaceQuads` already removes the space quads (collapse the vertices, the renderer draws nothing). So hiding works **even if U1/U2 show that vertex alpha is ignored**. Only a smooth fade *into* hiding needs alpha; without it the HUD would pop in and out (perhaps with a short delay so it does not flicker at the edge).
- **Where the mouse brings it back:** the HUD's rectangles are still known while it is hidden (the game keeps submitting its quads; only what reaches the screen changes), so "mouse over the HUD" works the same as for the fade.
- **Clicks:** while hidden, the game still has its HUD there: its buttons answer and its over-HUD test (`0x5171E8`) blocks world clicks in that area. Since moving the mouse there brings the HUD back, the player always sees what they click; but the world shown under a hidden HUD can't be clicked through it. Making it clickable (passing clicks to the world while hidden) is a separate, larger change: not proposed.
- **Information:** hidden HUD = no health/mana bulbs or selected move on screen. Possible rules (Phase 3, user's choice): show the HUD for a few seconds when health or mana changes, when it drops below a level, in combat, or with a key.
- **Same exclusions** as the fade: the cursor, tooltips, cursor text, combat numbers, messages (e.g. the quest message centred over the bar: decide whether it stays), menus, conversations.

**Settings (proposed, decided by the user):** `[Interface] HudFade` = opacity when the mouse is away, in percent (100 = off, the default for the first build; e.g. 60; **0 = hidden completely**, section 4b), and possibly `HudFadeTime` (ms). One setting covers both options. Classified for `[Debug] Stock` (changes the picture: off with Stock). Listed in the shipped ini, `SETTINGS.txt`, README.

## 5. Phases

| Phase | What | Exit check | Status |
|---|---|---|---|
| 0 | **Logging** (Log=1 only, shipped off): (a) frame captures print each draw's diffuse colours (**done**: `col <ARGB>`, one value per draw); (b) once per HUD bucket and material, a `hud fade:` line with the renderer's `SRCBLEND` / `DESTBLEND`, texture-stage alpha op and `ZWRITEENABLE` (read from the renderer's tables or caught at `RenderStateSet` / `RenderStateSetStage`); (c) a line each time "mouse over HUD" changes (frame, part). | One play session: U1, U2 and the depth part of U6 answered from the log. | (a) done 2026-12-06; (b), (c) not started |
| 1 | **Test switch** `[Debug] HudFadeTest=<percent>` (developer only, not in the shipped ini): every HUD quad at that fixed alpha, ours included, no hover logic; 0 = collapsed (hidden). | User's F11 screenshots at 50 % and at 0, **in `Hud=right` and `Hud=extended`**: U1, U2, U4-U7 answered; nothing of the HUD left at 0 (3D models, text, highlights, our bar and orb tops). | not started |
| 2 | **The feature:** hover detection, timed fade, `[Interface] HudFade`; replay tests (fade applied to HUD quads only, not cursor/tooltips/menus/conversation; alpha scaled not overwritten; hover in and out; Stock off; Layout=0 or `Hud=stretched` still correct). | Replay ALL PASSED; user's play test. | not started |
| 3 | **Polish:** times, margin, which parts fade, optional rules (stay solid in combat, at low health, while dragging an item). | User's decision. | not started |

## 6. Will the logs need updating?

Yes, a little (Phase 0). Today's frame captures print caller, bucket, material, position, depth and `rhw`, but **not the vertex colours**, and nothing logs the blend state per material. These are the two facts that decide whether the simple design (vertex alpha) works. Both are small additions behind `[Debug] Log=1` / `FrameCapture=1`, which ship off. A hover-change line helps tune the "over the HUD" area. The Phase 1 test switch then shows the result on screen, which no log can.

## 7. Risks

- **Draw order (U6), the first to settle:** a HUD drawn before the world can't show the world through it; fixing that means drawing the HUD later, a bigger change than the fade itself.
- **Our own quads:** the extended bar and orb tops are drawn by the mod; any fade or hide must cover them, or the bar stays solid while the column fades.
- Vertex alpha ignored by the HUD's materials (U1/U2): needs state changes or another bucket, more risk of side effects on other draws.
- Layered pieces look patchy (U4, U7): more likely with the extended bar (fills, orb tops, compass, models stacked); option B is a large change.
- **Hide-only (`HudFade=0`) avoids the first three risks** (collapsing needs no blending and no draw-order change): the safest piece to build first if the fade proves hard. Its own limit stays: the hidden area still blocks world clicks (section 4b).
- Faded HUD over a bright world can make HUD text hard to read; the text may need to stay solid or fade less.
- The game's own alpha tricks (highlights, bulbs filling) must keep working: always multiply, never replace.
- Everything must stay off in menus, conversations, `Stock`, and when the HUD layout code is off.

## 8. User's decisions

| Question | Decision |
|---|---|
| Build it? | not yet (user, 2026-12-06: plan first, build only when told; again after the review: update the doc, build nothing) |
| Order after the review | proposed: phase 0 (b)/(c), then phase 1 screenshots in `right` and `extended`, then choose fade or hide-only; open |
| Opacity when faded, fade speed | open |
| Hide completely as an option | wanted (user, 2026-12-06): `HudFade=0`, section 4b |
| When hidden: show it again on health/mana change, low health, combat, a key | open |
| Which parts fade (whole HUD, text, 3D models) | open |
| Rules to stay solid (combat, low health) | open (proposed: none in the first build) |
| Default on or off | open (proposed: off at first) |
