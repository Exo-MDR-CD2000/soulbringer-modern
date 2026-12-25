# HUD fade: plan

**Status (2026-12-24): phases 1H, 2H, 1F and 2F built and checked in game**: `[Interface] HudFade` (0 hidden, 1-99 see-through, 100 solid; solid over the HUD, fades 0.3 s after the mouse leaves over 0.4 s; sessions 12860, 22212, 9256). Open: layers that overlap are less transparent (U4: the compass on its orb) (`[Debug] HudFadeTest=0`, `src/hud_fade.inc`; session 25768, `Hud=extended`: the world shows cleanly where the HUD was, cursor and tooltips kept); U8 answered from its captures. Next (user's choice): fix the overlap (depth pre-pass after phase 0 (b), or option B), or polish (phase 3). The user's idea; build only when the user says so. Reviewed 2026-12-06 after the extended HUD and the HUD sharpness fixes: section 2b, U3 answered, U6 raised, U7 added. **Second review 2026-12-24** (section 2c): brought up to date with the code (new emitters, `LongText`, live settings, F10 menu and launcher table, Sharp* world options); **U6 answered from an existing capture: the HUD is drawn before the world and holds it back by depth**, so a see-through HUD needs its quads moved after the world, while hiding works in place. The design (section 4) now has two routes: hide (simple) and fade (move the HUD later). **User's direction (2026-12-24): hide first, a semi-transparent option as well (route F, after hiding), instant in / slow out, the whole HUD (the quest message stays), `[Interface] HudFade`, off by default** (section 8).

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

## 2c. Second review (2026-12-24): the code as it is now

**Draw order, from session 30424 capture 14** (`Hud=extended`, gameplay, 4K; `SoulbringerModern\logs\2026-12-24_18-05-10_SoulbringeVCnoeax_30424.log`, truncated at 6000 calls):

| Pass (ends at) | What is in it |
|---|---|
| 1, `RenderAllBuffers` #72 from `0042257C` | **the HUD**: column and bar tiles (`4B686A`, b0, `m=49`/`4A`), orb-top sprites (`4A9195`, b2), the column's UI 3D models (`0048EA4B`, b2, `m=3D`, rhw 0.333, colours `FF77..`-`FF7B..`: lit, not `FF808080`) |
| 2, #2015 from `0050D187` | the compass (`4A9195`, b2, `m=59`), the two gauge fills (`4B686A`, b0, `m=4D`), then **the world** (`0043B4F1`, `0050E8F1`, `0050ED97`, `0050EFE6`, b0, rhw < 0.1) |
| 3-6, #3308 / #4599 / #4608 / #4619 | more world (`0048EA4B` b2, `0048ECAB` b4, `0042C76B` b1 page 89 effects, `00552D40` sorted characters) |
| EndFrame | not in the capture (truncated); the cursor, tooltips and HUD text are drawn late (the F10 menu's work, DEVLOG 2026-12-09) |

- **U6 answered (by inference, solid):** the world is drawn after the HUD over the whole screen (419 of 990 world draws reach under the HUD, section 2b), yet the HUD stays visible. Only depth explains it: the HUD's 2D quads are at `z = 1.526e-5 * d` (`d` 9.9 down to 2; RENDERER_API "Depth conventions"), nearer than almost all of the world, and they **write depth**. (The 2026-12-09 note "tiles and sprites evidently do not write depth" does not follow from its evidence: the F10 panel at z 0.0001 is nearer than the tiles' z 0.00015, so it passed either way.)
- **What this means:** lowering the HUD's vertex alpha in pass 1 would blend it with what is in the back buffer before the world (cleared or old picture), and its depth would still cut the world away: a **darker HUD, not a see-through one**. A see-through HUD must be drawn **after** the world: its quads copied out of pass 1 (collapsed there) and added again, faded, in a later pass. Every HUD vertex is already transformed (`XYZRHW`), the UI models' too, so copying them is only copying 32-byte vertices.
- **Hiding works where it is:** a collapsed quad draws nothing and writes no depth, so the world (already drawn there by the game) shows. An alpha of 0 would also do (alpha test `ALPHAREF = 0` rejects it, so no depth) if the stage multiplies by vertex alpha, but collapsing does not depend on U1/U2.
- **Part of the HUD is not in pass 1:** the compass and the gauge fills are in pass 2 (before the world in call order); with `Hud=extended` the fills are taken (`WS`) and drawn again by `wh_emit` in that pass's flush. The HUD's text (column labels, enemy name) is later. All of them must follow the same rule.
- **Vertex alpha does blend in bucket 3 at EndFrame:** the F10 panel's 93 % interior shows the options labels faintly (DEVLOG 2026-12-09, session 5316), and the EAX notice fades there. U1/U2 stay open for buckets 0 and 2. The renderer modulates vertex colour 2x (`0x80` = the texture's own colour, DEVLOG 2026-12-09).

**Code changes since 2026-12-06 that the feature must respect:**

- **More of our own emitters at the end of `ui_flush`** (`src/ui_layout.inc` ~line 990): `wh_emit` (extended bar, fills), `ot_emit` (orb tops), `hc_emit` (`[Fixes] HudCompass`, the rotated compass, keeps the tiles' bucket across passes), `sc_emit` (`SharpCursor`, never faded), `cu_emit`, `wm_emit`, `mo_emit`, `so_emit`, `mb_emit`, `os_emit`, `db_emit`, `tc_emit` (all menu-only or conversation-only: never faded). The HUD set is `wh_emit`, `ot_emit`, `hc_emit` plus the game's HUD quads; one helper must cover all of them.
- **`HudTexels`** (`hud_texels.inc`) only changes UVs: nothing extra.
- **`[Fixes] LongText`** (`text_buffer.inc`): counts vertices per (bucket, material) per pass (`tbf_before`/`tbf_add`, reset at `tbf_pass_end`). Quads moved to a later pass must be counted there, or a full buffer draws early and drops order.
- **Live settings** (`src/live_settings.inc`, table `{section, key, default, min, max, &var, LS_*}`): `HudFade` can be live (`LS_UI`); a fade needs no reload.
- **F10 menu and launcher** share `src/settings_table.inc`: a new setting needs a row there (`SM_SL("Interface", "HudFade", ..., 0, 100, 100, 10, '%', SM_EXP)` or a choice row), its description from the comments above its key in the shipped ini, and the menu's texture has limited room (DEVLOG: spell orbs went under `MenuHudOrbs` for that reason).
- **`[Debug] Stock`:** `HudFade` changes the picture, so Stock turns it off; any `HudFadeTest` developer key goes in `stock_test`'s lists or the replay test fails.
- **The device's state can be read now:** the world diagnostics and `SharpPlayer`/`SharpNPCs`/`SharpMovementTrail` (`sharp_characters.inc`, `sharp_movement_trail.inc`, `texture_edges.inc`) call `IDirect3DDevice7` `GetTextureStageState`/`SetTextureStageState` (vtable 36/37) around the renderer's state-block call `C5A0`. `GetRenderState` is vtable 21: phase 0 (b) can read `ALPHABLENDENABLE`, `SRCBLEND`, `DESTBLEND`, `ZWRITEENABLE`, `ALPHAFUNC` per bucket the same way, without new patch sites.
- **The world options are independent:** the Sharp* switches only change the world's magnification filter; they do not move or recolour HUD quads.
- **`ChoiceHighlight`, dialog boxes, options screen:** conversation and menu frames only, outside the fade.

## 3. What we don't know yet

| # | Question | Why it matters | How to answer |
|---|---|---|---|
| U1 | Do the HUD's materials (tiles in bucket 0, sprites in bucket 2) blend with `SRCALPHA` / `INVSRCALPHA`, or are they drawn `ONE` / `ZERO`? | With `ONE` / `ZERO` vertex alpha changes nothing (or is only alpha-tested). | **Open for buckets 0 and 2; bucket 3 blends** (F10 panel, EAX notice; 2c). Phase 0 (b): `GetRenderState` at the state-block call, as the Sharp* code reads stage states. Only the fade needs it, not hiding. |
| U2 | Does the texture stage multiply texture alpha by vertex alpha (`ALPHAOP = MODULATE`, `ALPHAARG2 = DIFFUSE`)? | If the stage takes alpha from the texture only, vertex alpha is ignored. | Yes in bucket 3 (2c); buckets 0/2 as U1 (`GetTextureStageState` stage 0, states 4-6). If not, the moved HUD can go in bucket 3, which is known to blend. |
| U3 | What vertex colours does the game write into HUD quads today (always `FFFFFFFF`, or tinted, e.g. bulbs and highlights)? | The fade must scale the game's alpha, not overwrite it. | **Answered (2026-12-06):** `FF808080` on every flat HUD quad; the column's UI models are lit (`FF777777`-`FF7B7B7B`, 2026-12-24). Still multiply the alpha byte only, never replace. |
| U8 | Where in the later passes should the moved HUD go so it is over the world but under the cursor, tooltips, HUD text and combat numbers? | Added at EndFrame like the F10 panel, it would cover the cursor. | **Answered 2026-12-24** (session 25768 capture 1, not truncated): the last world pass ends at `005EF44C`; the next pass (ends at `005EFB36`) holds the tooltip box (bucket 4) and the column's text (bucket 3); the cursor is alone in the last flush before EndFrame. The moved HUD goes into the `005EFB36` pass in buckets 0/2. |
| U4 | How do the overlapping HUD layers look when each is faded on its own? | Lower layers show through upper ones (frame through orbs, icon through its slot), which may look patchy. | **Seen 2026-12-24** (session 22212): overlaps add up (50 % over 50 % covers about 75 %): the compass on its orb looks less transparent (user). Fix options: a depth pre-pass with our own z per layer (needs phase 0 (b): depth test and format), or option B. |
| U7 | Do the layers of the extended bar (our bar and fills from `0xF3`, orb tops, compass, models, the unidentified `tpage89` sprite at the centre orb) fade evenly, given that ours are drawn at the end of the flush? | Pieces drawn by us and by the game may fade at different moments or stack differently. | Phase 1 with `Hud=extended`. |
| U5 | Can the UI 3D models (weapon icon, items in the column) be faded? | They are lit meshes drawn with depth; their material may not blend. | Partly: they are pre-transformed triangles in pass 1 (`0048EA4B`, b2, `m=3D`), so they can be hidden and moved like the rest. Whether they blend: phase 1. Overlapping triangles of one model faded on their own may show their back faces through: may need to stay hidden-only. |
| U6 | Does the screen draw the HUD before or after the world, and does the HUD write depth? | A HUD drawn first can't show the world through it. | **Answered 2026-12-24 (section 2c): before, in a pass of its own, and it writes depth** (inferred from capture 14 of session 30424: the world drawn after over the whole screen, the HUD still on top). The simple in-place fade fails; hiding in place works. Phase 0 (b) confirms `ZWRITEENABLE`. |

## 4. Design (proposed; revised 2026-12-24 after U6)

Two routes, one setting. Hiding (route H) is small and does not depend on any open question; fading (route F) needs the HUD drawn after the world.

- **Which quads are the HUD:** gameplay frames only (`g_mode == 0`, not conversations, not menus); the game's HUD quads (bar and column evidence: `C_TILES`, `C_SPRITE` except the cursor, `C_HOVER`, the column's UI models, the compass, the gauge fills) and ours (`wh_emit`, `ot_emit`, `hc_emit`), through **one helper** so a new emitter cannot forget it. Never the cursor (`sc_emit` either), tooltips and their text, cursor text, combat numbers, messages (quest message over the bar: user's choice), the F10 menu, the EAX notice.
- **Over the HUD:** the real mouse (`g_hmRX`, `g_hmRY`) inside a drawn HUD part's rectangle (`ui_hud_aim`; the extended HUD's knot map), plus a margin; the rectangles stay known while the HUD is hidden (the game keeps submitting it). Without `HudMouse` or with `Hud=stretched`: the game's cursor and the HUD rectangles.
- **Timing:** the fade value moves to its target over a set time (proposed: 0.15 s in, 0.5 s out, after a short delay of about 0.3 s before it starts to go, so a mouse passing over the edge does not make it flicker); ticks at EndFrame (`GetTickCount`; this game never calls FlipScene).
- **Route H, hide (`HudFade=0`):** in `ui_flush` collapse every HUD vertex to one point (as `HideSpaceQuads`), and skip our emitters' HUD quads. The world is already drawn there by the game, and nothing writes depth over it. Popping in and out: shown at once when the mouse comes, hidden after the delay. A smooth fade into hiding needs route F.
- **Route F, fade (`HudFade` 1-99):** while not fully solid, copy the HUD's quads (vertices, bucket, material, draw argument) out of their passes and collapse them there; add the copies again, alpha byte multiplied (`a' = a * fade / 255`, colour words copied as 32-bit words: CLAUDE.md code rule), in a pass after the world and before the cursor, tooltips and text (U8), counted by `LongText`'s `tbf_add`. Solid (100 %, mouse over it): nothing moved, the game's own drawing. In the moved copies depth no longer matters for the world (drawn after it); within the HUD the order of layers must be kept (copy order = draw order inside one bucket and material; tiles before sprites). If buckets 0/2 ignore vertex alpha (U1/U2), the copies go in bucket 3 (proven to blend), with point sampling checked.
- **If U4/U5/U7 look patchy:** option B, the finished HUD drawn into a texture of ours and shown as one faded quad. Much more work; only if the user wants it. Or the UI models only hidden, never half-faded.

### 4b. Hiding the HUD completely (second option)

- **Doable, and much simpler than the partial fade (confirmed 2026-12-24 by U6).** A hidden HUD needs no blending and no change of draw order: its quads collapsed in `ui_flush` (as `HideSpaceQuads`) draw nothing and write no depth, and the world the game already draws there shows. Works **whatever U1/U2 say**. Only a smooth fade *into* hiding needs alpha; without it the HUD would pop in and out (perhaps with a short delay so it does not flicker at the edge).
- **Where the mouse brings it back:** the HUD's rectangles are still known while it is hidden (the game keeps submitting its quads; only what reaches the screen changes), so "mouse over the HUD" works the same as for the fade.
- **Clicks:** while hidden, the game still has its HUD there: its buttons answer and its over-HUD test (`0x5171E8`) blocks world clicks in that area. Since moving the mouse there brings the HUD back, the player always sees what they click; but the world shown under a hidden HUD can't be clicked through it. Making it clickable (passing clicks to the world while hidden) is a separate, larger change: not proposed.
- **Information:** hidden HUD = no health/mana bulbs or selected move on screen. Possible rules (Phase 3, user's choice): show the HUD for a few seconds when health or mana changes, when it drops below a level, in combat, or with a key.
- **Same exclusions** as the fade: the cursor, tooltips, cursor text, combat numbers, messages (e.g. the quest message centred over the bar: decide whether it stays), menus, conversations.

**Settings (proposed, decided by the user):** `[Interface] HudFade` = HUD opacity in percent while the mouse is away (100 = off; **0 = hidden**; 1-99 = see-through, route F). Live (`live_settings.inc`, `LS_UI`), a slider row in `settings_table.inc` (F10 menu and launcher; label e.g. "HUD when mouse is away"), `SM_EXP`. Optional `[Interface] HudFadeDelay` (ms before it goes, default 300) only if the user wants to tune it; otherwise fixed times. Classified for `[Debug] Stock` (changes the picture: off with Stock). Described in the shipped ini, `SETTINGS.txt`, README. Default: 100 (off) at first.

## 5. Phases

| Phase | What | Exit check | Status |
|---|---|---|---|
| 0 | **Logging** (`Log=1` only, shipped off): (a) frame captures print each draw's colour (**done**: `col <ARGB>`); (b) once per bucket in gameplay, a `hud fade:` line with `ALPHABLENDENABLE`, `SRCBLEND`, `DESTBLEND`, `ZWRITEENABLE`, `ALPHAFUNC`/`ALPHAREF` (`GetRenderState`, vtable 21) and stage 0 `ALPHAOP`/`ALPHAARG1`/`ALPHAARG2`, read at the renderer's state-block call like the Sharp* code; (c) a line each time "mouse over HUD" changes (frame, part); (d) one gameplay capture that is not truncated (the 6000-call limit), to see the EndFrame flush (U8). | One play session: U1, U2, U8, depth part of U6 confirmed. | (a) done 2026-12-06; U6 answered by inference 2026-12-24; (b)-(d) not started |
| 1H | **Hide test** `[Debug] HudFadeTest=0` (developer only, not in the shipped ini, in `stock_test`): every HUD quad collapsed, ours included, no hover logic. | User's F11 screenshots in `Hud=right` and `Hud=extended`: the world under the whole HUD, nothing of the HUD left (models, fills, compass, orb tops, text, highlights); cursor and tooltips still there. | **done 2026-12-24** (`src/hud_fade.inc`, replay "hud fade"; session 25768, 11 screenshots with `Hud=extended`: clean; `Hud=right` replay only) |
| 2H | **The feature, hide only:** hover, delay, `[Interface] HudFade` (0 or 100 at first; other values treated as 100 until route F), live, F10/launcher row, Stock off; replay tests (HUD quads only, not cursor/tooltips/menus/conversation; hover in and out; Stock; `Hud=stretched`). | Replay ALL PASSED; user's play test. | **done 2026-12-24** (choice row Shown/Hidden, 300 ms delay, 6 canvas px margin; session 12860 in all five layouts) |
| 1F | **Fade test** `HudFadeTest=<1-99>`: HUD copies moved after the world at a fixed alpha. | Screenshots at 50 %: world seen through, layers acceptable (U4, U5, U7), cursor and tooltips on top. | **done 2026-12-24** (session 22212: world seen through, cursor and tooltips on top; overlapping layers less transparent, the compass most: U4 open) |
| 2F | **The fade:** timed fade between 100 and `HudFade`, and into hiding. | Replay; play test. | **done 2026-12-24** (slider 0-100; 300 ms delay, 400 ms fade; session 9256) |
| 3 | **Polish:** times, margin, which parts fade, rules (solid in combat, at low health, on a health/mana change, while dragging an item, a key). | User's decision. | not started |

## 6. Will the logs need updating?

For hiding: no (a hover-change line is useful but optional). For the fade: yes, a little: the captures print colours since 2026-12-06, but nothing logs the blend and depth state per bucket (phase 0 (b)), and a gameplay capture stops at 6000 calls before the EndFrame flush (phase 0 (d)). All behind `[Debug] Log=1` / `FrameCapture=1`, which ship off.

## 7. Risks

- **Draw order (U6), settled 2026-12-24:** the HUD is drawn first and holds the world back by depth. The fade therefore means moving the HUD's quads to a later pass: more code, more chances to put them over the cursor or tooltips (U8), and the text buffer counts (`LongText`) to keep right. Hiding avoids all of it.
- **Our own quads:** the extended bar, its fills, the orb tops and the sharp compass are drawn by the mod; one helper must cover them, or the bar stays while the column goes.
- **Vertex alpha ignored** in buckets 0/2 (U1/U2): the moved copies go to bucket 3; its filter must be checked (sharpness fixes must not be undone).
- **Patchy layers** (U4, U5, U7): more likely with the extended bar (fills, orb tops, compass, models stacked) and the UI models (back faces); option B is a large change.
- **Hidden HUD hides information** (health, mana, the selected move) and its area still blocks world clicks (the game's over-HUD test `0x5171E8`).
- Faded text over a bright world can be hard to read.
- The game's own alpha must be kept: multiply the alpha byte, never replace the colour.
- Everything stays off in menus, conversations, `Stock`, and when the HUD layout code is off (`Layout=0`).

## 8. User's decisions

| Question | Decision |
|---|---|
| Build it? | step by step: phase 1H built on the user's word (2026-12-24, "Build the test switch") and checked in game; each next phase only when told |
| Hide first, fade later (routes H then F)? | **hide first** (user, 2026-12-24); the fade later as its own step |
| Semi-transparent instead of hidden | **wanted as an option** (user, 2026-12-24): the HUD stays partly see-through while the mouse is away instead of disappearing; `HudFade` 1-99 (route F, phases 1F/2F); the opacity is the player's choice on the slider, its suggested value chosen from the 1F screenshots |
| Opacity when faded, fade speed, delay | **instant in, slow out** (user, 2026-12-24): shown at once when the mouse arrives, gone about 0.3 s after it leaves (a fade-out once route F exists); opacity open until route F |
| Hide completely as an option | wanted (user, 2026-12-06): `HudFade=0`, section 4b |
| When hidden: show it again on health/mana change, low health, combat, a key | open (proposed: none in the first build) |
| Which parts fade (whole HUD, HUD text, enemy gauge, quest message, UI models) | **the whole HUD; the quest message over the bar, cursor and tooltips stay** (user, 2026-12-24) |
| Setting name, live, menu row | **`[Interface] HudFade`** (user, 2026-12-24), percent (100 off, 0 hidden, 1-99 see-through later), live, a slider in F10 and the launcher |
| Default on or off | **off (100)** while experimental; Stock off (user, 2026-12-24) |
