# HUD fade: plan

**Status (2026-12-24): phases 1H, 2H, 1F and 2F built and checked in game**: `[Interface] HudFade` (0 hidden, 1-99 see-through, 100 solid; solid over the HUD, fades 0.3 s after the mouse leaves over 0.4 s; sessions 12860, 22212, 9256). Open: layers that overlap are less transparent (U4: the compass on its orb) (`[Debug] HudFadeTest=0`, `src/hud_fade.inc`; session 25768, `Hud=extended`: the world shows cleanly where the HUD was, cursor and tooltips kept); U8 answered from its captures. Overlap fix (section 4c (a), the depth pre-pass, user's choice 2026-12-24): **built and checked in game** (phase 1L, `[Debug] HudFadeLayers=1`, on by default; session 9020, user: "That seemed to have fix the compass issue"; device state as inferred). **Solid in combat** (section 4d (C), user's choice): **built and checked in game** (`D3d7Lib.dll` `b751af8622b4`; user, 2026-12-24: "I think that worked out nicely"). **Phase 3 (2026-12-24, user's choice): low health only** (solid below 30 % health; no key, gauges fade with the rest, times fixed): built, not yet seen in game (`D3d7Lib.dll` `952b3b04729e`). The user's idea; build only when the user says so. Reviewed 2026-12-06 after the extended HUD and the HUD sharpness fixes: section 2b, U3 answered, U6 raised, U7 added. **Second review 2026-12-24** (section 2c): brought up to date with the code (new emitters, `LongText`, live settings, F10 menu and launcher table, Sharp* world options); **U6 answered from an existing capture: the HUD is drawn before the world and holds it back by depth**, so a see-through HUD needs its quads moved after the world, while hiding works in place. The design (section 4) now has two routes: hide (simple) and fade (move the HUD later). **User's direction (2026-12-24): hide first, a semi-transparent option as well (route F, after hiding), instant in / slow out, the whole HUD (the quest message stays), `[Interface] HudFade`, off by default** (section 8).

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
| U4 | How do the overlapping HUD layers look when each is faded on its own? | Lower layers show through upper ones (frame through orbs, icon through its slot), which may look patchy. | **Seen 2026-12-24** (session 22212): overlaps add up (50 % over 50 % covers about 75 %): the compass on its orb looks less transparent (user). Options and costs: **section 4c** (2026-12-24): (a) depth pre-pass with our own z per layer (recommended), (b) option B, (c) partial fixes, (d) stencil. |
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

### 4c. Overlapping layers when see-through (U4): options (2026-12-24)

**The problem.** In the late pass every HUD copy is blended on its own, so where layers overlap the HUD covers 1 - (1 - a)^2 of the world instead of a: at 50 % that is 75 % (the compass on its orb, user, session 22212, `SBM_22212_001`). The same happens, less visibly, for the orb tops over the bar, item models over their slots, and the triangles of one UI model over each other (U5). Wanted: at each pixel only the **top** layer blended, at a.

**Facts that decide between the options** (2026-12-24):

| Fact | Value | Source |
|---|---|---|
| Depth buffer format | **D24S8**: 24-bit depth (one step = 6e-8) **and an 8-bit stencil** | DXWrapper's log, test folder `dxwrapper-soulbringevcnoeax.log` line 170 (`CreateSurface2 Found depth stencil surface: D3DFMT_D24S8`), session 9256 |
| Depth function | **LESS or LESSEQUAL** (exact one not logged) | inferred: the HUD (z 3e-5 to 1.5e-4, drawn first) holds back the world (z 0.02 and more, drawn later); only a "nearer wins" test does that |
| Depth writes in buckets 0 and 2 | **on** | inferred: the orb tops (bucket 2, drawn before the world) stay visible above the bar over the world; tiles (bucket 0) likewise |
| Alpha test | rejects alpha 0 (`ALPHAREF = 0`, function GREATER or NOTEQUAL) | inferred: the orb tops' transparent texels do not cut holes in the world drawn after them; static reading (section 2) |
| Vertex alpha blends in buckets 0 and 2 | yes | phase 1F in game (session 22212) |
| The renderer draws per (bucket, material), not in submission order | yes | RENDERER_API "Drawing model" |
| A pass between the last world pass and the late pass | **`RenderAllBuffers` from `005EF44C` is empty** (called right after `005EF21A`) | session 22212 capture 1, calls 5176/5177 |
| The proxy may call `RenderAllBuffers` itself for a pass of its own | yes, done by `SharpCursor` (`src/soulbringer_modern.c`, `CursorPassFn`) | code |
| HUD z in captures | printed as `0.000` (three decimals): the game's own z per layer cannot be read there | captures |

So every fact option (a) needs is measured or firmly inferred; the exact depth function is the one fact still open, and (a) is designed to work with either LESS or LESSEQUAL.

**(a) Depth pre-pass with our own z per layer (recommended).**
- *How:* the copies `hf_take`/`hf_draw_quad` keep are numbered in draw order (k = 0 bottom ... n-1 top; the game's tiles, then sprites and models, then ours as today). Each copy k gets its own depth `zk = Z0 - k * G` (proposed `Z0` = 1.9e-4, `G` = 2.4e-7, about 4 steps of the 24-bit buffer: 160 layers fit between 1.52e-4 and 1.9e-4, so behind every 2D UI layer drawn later (text, tooltips, cursor: at most 9.9 x 1.526e-5 = 1.51e-4) and in front of the world (0.02 and more)). A UI model's triangles keep their order inside the model: its group's z range mapped into one layer's band, so the model's own depth still picks its front surface.
  1. **Pre-pass**, in the empty pass that ends at `005EF44C` (or, safer, in a pass of our own: after that `RenderAllBuffers` returns, add the copies and call `RenderAllBuffers` ourselves, as `SharpCursor` does): every copy at depth `zk` with its alpha byte set to a tiny value (proposed 2-4 of 255, a 1-1.5 % tint). The alpha test keeps transparent texels out, so each pixel's depth becomes the depth of its top covering layer; the colour barely changes.
  2. **The real copies**, in the late pass as now, at `zk - G/2` and alpha `a`. At each pixel only the top layer passes the depth test (with LESS and with LESSEQUAL alike, thanks to the half-step); lower layers fail there and show only where nothing covers them.
- *Fixes:* the compass on its orb, orb tops over the bar, items over their slots, and a model's back faces (U5) all at once; no render state is changed.
- *Cost:* small to medium: about 60-100 lines in `hud_fade.inc` (z per copy, the pre-pass emit), one hook at `005EF44C` (or the extra `RenderAllBuffers` call) in `soulbringer_modern.c`, `LongText` counts for the pre-pass (`tbf_add`), replay test cases (z order, pre-pass before the late pass, alpha bytes, models kept in order). Draw cost: twice up to 160 quads per faded frame: nothing.
- *Risks:* (1) the depth function or depth writes are not what the inference says: then lower layers still show (no worse than today) or nothing shows; seen at once in the first screenshot, and the build logs the state (below). (2) A pass at `005EF44C` missing in some frames (another area, effects): fall back to today's drawing for that frame, or use our own `RenderAllBuffers` call. (3) Bilinear sprite edges whose alpha rounds to 0 in the pre-pass leave a 1 px fringe where the lower layer still blends: barely visible. (4) World geometry nearer than 1.9e-4 would cut the copies (the game's own HUD at 1.5e-4 already has this limit; not seen).
- *Check in the same build (the phase 0 (b) line, `Log=1`):* once per bucket in gameplay, `GetRenderState` (`IDirect3DDevice7` vtable 21, device at `D3d7Lib_orig` + `0x21FC8`, read after the state-block call `C5A0` as `world_capture.inc` reads stage states) for `ZENABLE` (7), `ZWRITEENABLE` (14), `ZFUNC` (23), `ALPHAFUNC` (25), `ALPHAREF` (24), `SRCBLEND` (19), `DESTBLEND` (20), `STENCILENABLE` (52). It confirms the inferences above; if `ZFUNC` turns out to be another function, the half-step changes sign.

**(b) Option B: the HUD drawn into a texture of ours and shown as one faded quad.**
- *How:* create a render-target texture (bar and column packed, about 4096 x 512 A8R8G8B8 = 8 MB at 4K, or the whole screen = 32-64 MB), switch the device's render target to it (the renderer's own `SetRenderTarget` export is never used by the game and its arguments are unknown; or the device directly), draw the HUD's quads into it with its own depth, switch back, draw it as one or two faded quads in the late pass.
- *Fixes:* everything, exactly (the finished HUD fades as one picture).
- *Cost:* large: render targets through DXWrapper's Direct3D 7-to-9 layer (untested), a depth surface for the target, device state saved and restored, lost devices on alt-tab (the texture must be recreated), texture memory in the 2 GB (MEMORY_PLAN), and the HUD's sharpness (bucket 0 point-sampled, bucket 2 smoothed) kept by drawing the texture 1:1 with point sampling.
- *Risks:* DXWrapper's support for render-target textures and `SetRenderTarget` under `Dd7to9`; alt-tab crashes like KNOWN_CRASHES #3; memory. Not recommended unless (a) fails.

**(c) Cheaper partial fixes (no depth work).**
- *(c1) The compass copy at a lower alpha* (e.g. half the HUD's percent): the compass looks lighter, but the orb under it still shows through it and the world under the compass stays at 62 % covered instead of 50 % (it can never reach 50 % this way). A few lines; only the compass.
- *(c2) Top layers hidden while see-through* (compass, orb tops, item models drawn only when the HUD is solid): even 50 % everywhere, but the compass and items vanish while the mouse is away. A few lines; information lost.
- *(c3) The compass drawn solid or not at all* (100 % while the rest fades, or hidden): solid stands out more than today; hidden = (c2) for the compass only.
- These fix only the pieces named; orb tops over the bar and items over slots stay stacked.

**(d) Stencil instead of depth.** The D24S8 buffer has a stencil: draw the copies top layer first with "stencil equal 0, then increment", so each pixel takes only its first (top) layer. Exact, but needs render states changed and put back around our draws (`SetRenderState`, vtable 20: `STENCILENABLE`, `STENCILFUNC`, `STENCILPASS`), the copies drawn in reverse order, which the renderer's per-(bucket, material) drawing does not allow without one pass per layer, and the renderer's own state cache kept in step. More invasive than (a) for the same result: not recommended.

**Built (2026-12-24, phase 1L):** (a) as below; the state line reads the device's state at the moment of the pre-pass (not per bucket: the depth states are not expected to differ by bucket; per-bucket reading through the `C5A0` sites stays possible if the screenshots disagree).

**Recommendation (before the build):** (a), built as a test first (behind `[Debug] HudFadeTest` 1-99 and then `HudFade`), with the state line of phase 0 (b) logged in the same build; the user's screenshot at `HudFade=50` with the compass decides. A logging-only step first is possible but not needed: every fact (a) relies on is measured (D24S8, the empty pass) or firmly inferred, and if (a) misbehaves the log says why and today's drawing stays as the fallback.

### 4d. Solid in combat (user's wish, 2026-12-24; (C) built and checked in game)

**The wish:** in a fight the HUD stays dimmed (or hidden) unless the mouse is over it; it should turn solid while fighting. This is the first rule of phase 3 ("solid in combat, at low health, on a health/mana change").

**Signs of a fight the mod can see** (from the widescreen HUD's piece table, WIDESCREEN_HUD_PLAN 3.6, sessions 3368 and 4272):

| # | Sign | What the mod sees | Known | Open |
|---|---|---|---|---|
| 1 | **The enemy's gauge on the bar** | a `tpage77` fill (`4B686A`, bucket 0, material `4D`) in the enemy's lower row (canvas x from 355.167, y 455.8-471.3) and the enemy's name as text in the row above; already handled by the layout in every HUD layout (the extended bar takes the fills, `g_whFillV`) | drawn in a fight with a Brigand (session 3368: full, then damaged) | **when the game shows it**: only while fighting, or also while the mouse is over an enemy or an enemy is selected; how long it stays after the enemy dies or flees. Not in any capture since (sessions 22212, 25768, 9256: no enemy fill) |
| 2 | **The player's health or mana going down** | the player's fill widths (health from canvas x 162.667, y 431.3-446.9; mana y 455.8-471.3; full = 147 texels) are known every frame | certain: a fill quad whose width is the value | none; but a fight where the player is not hit yet does not count |
| 3 | **Damage numbers** | the floating hit numbers are glyphs of `numr` / `numg` (own font objects, loaded at `0x67FE78` / `0x67FEF5`; DEVLOG session 15904) | they appear on every hit, the player's or the enemy's | telling their glyph batches from other text in a release build (the fonts share pages `4E`-`51`; the font object is known at add glyph) |
| 4 | **The game's own combat state** | a flag or mode in the game's memory (e.g. what switches to fight music, or the player's attack stance) | probably exists | not found yet: needs reading the game's code and a logging session |

**Options:**
- **(A) Enemy gauge (sign 1), with a hold:** the HUD solid while the enemy gauge is drawn and for a few seconds after (proposed 3 s), so it does not flicker when the gauge blinks or between enemies. Small (a test in `ui_flush` beside the fill handling, the hold in `hf_mouse`); works in every layout. Risk: if the gauge also shows when the mouse merely points at an enemy, the HUD would light up then too (perhaps fine: the player is about to fight).
- **(B) Health or mana going down (sign 2), with a hold:** solid for a few seconds after each drop; also covers poison, traps and falls. Small and certain. Misses the start of a fight before the first hit. Can be joined with a low-health rule (solid below e.g. 30 %).
- **(C) A and B together (recommended):** the HUD solid while an enemy gauge is shown or for 3 s after the player loses health or mana. Both small; a `hud fade: combat ...` log line (`Log=1`) on each change, so one fight shows how the enemy gauge behaves.
- **(D) Damage numbers (sign 3):** catches hits on either side; more work to recognise the number font's batches; adds little over (C).
- **(E) The game's combat state (sign 4):** the most exact, but research first (code reading and a logging session), unknown cost.

**Setting:** proposed none at first (in combat the HUD is solid whenever `HudFade` is below 100); a switch (e.g. `[Interface] HudFadeCombat`, live, a row in F10 and the launcher) only if the user wants to turn it off. Classified for Stock (follows `HudFade`).

**Recommendation:** (C), built as a test with the log line; one fight at `HudFade=50` with `Log=1` checks it and shows when the enemy gauge appears.

**Built (2026-12-24, (C), user: "Build (C) as a test"):** `hf_fill` (hud_fade.inc), called from the quad loop of `ui_flush` for every gauge fill the game draws in gameplay (`wh_is_fill`, before the layout moves or the extended bar takes it, so every layout): a fill whose left edge is right of canvas x 300 is the enemy's gauge (time noted); otherwise the player's health (upper row) or mana (lower row), a drop of more than 0.5 px against its last width noted. `hf_combat`: either within `HF_COMBAT_MS` = 3000 ms; `hf_mouse` then treats the HUD as under the mouse (solid; when the fight is over, the usual 300 ms delay and 400 ms fade). One frame late: the fills are drawn after the HUD in a frame (pass 2). With `Log=1`: `hud fade: combat: the enemy's gauge is shown / health went down / mana went down (HUD solid)` and `hud fade: combat over ...`. No setting (follows `HudFade`; nothing with Stock). Mana spent on a spell out of a fight also shows the HUD for 3 s (as agreed: health or mana).

## 5. Phases

| Phase | What | Exit check | Status |
|---|---|---|---|
| 0 | **Logging** (`Log=1` only, shipped off): (a) frame captures print each draw's colour (**done**: `col <ARGB>`); (b) once per bucket in gameplay, a `hud fade:` line with `ALPHABLENDENABLE`, `SRCBLEND`, `DESTBLEND`, `ZWRITEENABLE`, `ALPHAFUNC`/`ALPHAREF` (`GetRenderState`, vtable 21) and stage 0 `ALPHAOP`/`ALPHAARG1`/`ALPHAARG2`, read at the renderer's state-block call like the Sharp* code; (c) a line each time "mouse over HUD" changes (frame, part); (d) one gameplay capture that is not truncated (the 6000-call limit), to see the EndFrame flush (U8). | One play session: U1, U2, U8, depth part of U6 confirmed. | (a) done 2026-12-06; U6 answered by inference 2026-12-24; (b)-(d) not started |
| 1H | **Hide test** `[Debug] HudFadeTest=0` (developer only, not in the shipped ini, in `stock_test`): every HUD quad collapsed, ours included, no hover logic. | User's F11 screenshots in `Hud=right` and `Hud=extended`: the world under the whole HUD, nothing of the HUD left (models, fills, compass, orb tops, text, highlights); cursor and tooltips still there. | **done 2026-12-24** (`src/hud_fade.inc`, replay "hud fade"; session 25768, 11 screenshots with `Hud=extended`: clean; `Hud=right` replay only) |
| 2H | **The feature, hide only:** hover, delay, `[Interface] HudFade` (0 or 100 at first; other values treated as 100 until route F), live, F10/launcher row, Stock off; replay tests (HUD quads only, not cursor/tooltips/menus/conversation; hover in and out; Stock; `Hud=stretched`). | Replay ALL PASSED; user's play test. | **done 2026-12-24** (choice row Shown/Hidden, 300 ms delay, 6 canvas px margin; session 12860 in all five layouts) |
| 1F | **Fade test** `HudFadeTest=<1-99>`: HUD copies moved after the world at a fixed alpha. | Screenshots at 50 %: world seen through, layers acceptable (U4, U5, U7), cursor and tooltips on top. | **done 2026-12-24** (session 22212: world seen through, cursor and tooltips on top; overlapping layers less transparent, the compass most: U4 open) |
| 2F | **The fade:** timed fade between 100 and `HudFade`, and into hiding. | Replay; play test. | **done 2026-12-24** (slider 0-100; 300 ms delay, 400 ms fade; session 9256) |
| 1L | **Overlapping layers, depth pre-pass** (section 4c (a)): `[Debug] HudFadeLayers` (developer, default 1, not in the shipped ini; 0 = layers one by one, for comparison). Copies ranked by the game's depth (nearer higher, equal: later higher), rank r at `2.4e-4 - r * 4.8e-7`; pre-pass at alpha 4 of 255 after `RenderAllBuffers` from `005EF44C` (whatever that pass holds drawn first by our own call, then the pre-pass by the game's); late copies half a step nearer. Only with the device's `ZENABLE=1` and `ZFUNC` LESS or LESSEQUAL (read with `GetRenderState` at the pre-pass; one `hud fade: device state ...` line with `Log=1`). | User's screenshots at `HudFade=50`: the compass as see-through as the rest; `HudFadeLayers=0` for comparison; the device line. | **done 2026-12-24** (`D3d7Lib.dll` `461743e57ff4`; session 9020: the compass fixed (user, no screenshot); device line `ZENABLE=1 ZWRITEENABLE=1 ZFUNC=4 (LESSEQUAL) ALPHATESTENABLE=1 ALPHAFUNC=5 (GREATER) ALPHAREF=0 ALPHABLENDENABLE=1 SRCBLEND=5 DESTBLEND=6 (SRCALPHA / INVSRCALPHA) STENCILENABLE=0`, pre-pass used) |
| 3 | **Polish:** times, margin, which parts fade, rules (solid in combat, at low health, on a health/mana change, while dragging an item, a key). | User's decision. | **solid in combat done 2026-12-24** (section 4d (C), checked in game); **low health built 2026-12-24** (user's choice of the rules: low health only, no show-HUD key, gauges fade with the rest, times fixed: 0.3 s delay, 0.4 s fade, 3 s combat hold, 6 px margin): solid while the health fill is below 30 % of full (`HF_LOW_PCT`, `HF_FULL_C` = 122.5 canvas units = 147 texels), one frame late, no setting; not yet seen in game |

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
| Opacity when faded, fade speed, delay | **instant in, slow out** (user, 2026-12-24): shown at once when the mouse arrives, gone about 0.3 s after it leaves, then a 0.4 s fade; opacity = the `HudFade` slider; **times stay fixed** (no settings; user, phase 3, 2026-12-24) |
| Hide completely as an option | wanted (user, 2026-12-06): `HudFade=0`, section 4b |
| When hidden: show it again on health/mana change, low health, combat, a key | **combat** (enemy gauge, health or mana down; section 4d) and **low health** (below 30 %); **no key** (user, 2026-12-24) |
| Which parts fade (whole HUD, HUD text, enemy gauge, quest message, UI models) | **the whole HUD; the quest message over the bar, cursor and tooltips stay** (user, 2026-12-24) |
| Setting name, live, menu row | **`[Interface] HudFade`** (user, 2026-12-24), percent (100 off, 0 hidden, 1-99 see-through later), live, a slider in F10 and the launcher |
| Default on or off | **off (100)** while experimental; Stock off (user, 2026-12-24) |
| Overlapping layers when see-through (U4): (a) depth pre-pass, (b) option B, (c) partial fixes, (d) stencil, or logging first (section 4c) | **(a), the depth pre-pass, as a test** (user, 2026-12-24: "Build the depth pre-pass as a test"; asked first which options are memory efficient: (a), (c) and (d) need almost none, (b) 8-64 MB); phase 1L |
| Solid in combat (section 4d): (A) enemy gauge, (B) health/mana drop, (C) both, (D) damage numbers, (E) the game's combat state | **(C) as a test** (user's wish, 2026-12-24: "prevent the HUD from dimming when in a combat state"; then "Build (C) as a test"); 3 s hold, no setting |

## 9. Renamed and a timing setting (2026-12-24)

- **User** (after the low-health check, which worked: "seems to work. I took screenshots"): the setting's name needed revising, and a helper setting for the fade's timing. Choices (asked): name **"HUD opacity"** (`[Interface] HudOpacity`; others offered: HUD auto-fade, Faded HUD opacity, a new label only); timing **one overall speed** (others offered: delay + fade, separate in and out, delay only).
- **Built:** `[Interface] HudFade` renamed `HudOpacity` (never released; old key not read, the test folder's ini converted), label "HUD opacity". New `[Interface] HudFadeTime` (experimental, default 100, 25-400 %, step 25, live, F10/launcher row "HUD fade time"; Stock: listed as mattering only while HudOpacity is below 100): the 0.3 s delay and 0.4 s fade both scaled; the HUD still comes back at once. Combat's 3 s hold is not scaled. **Checked in game** (user, 2026-12-24).
- Everything above that says `HudFade` means `HudOpacity` from now on.
