# Widescreen menus: plan

**Status (2026-12-14): art prototypes only. Nothing built in the mod, nothing committed but this file.** The user's idea, set aside earlier as perhaps not feasible and taken up on 2026-12-14 while the launcher is on hold (LAUNCHER_PLAN). Build nothing in the mod until the user says so.

## 1. Goal

Every full-screen menu drawn at 16:9 instead of pillarboxed at 4:3 (ROADMAP 0.2, "Menus pillarboxed"). Target 3840x2160 like the rest of the mod. The question asked first was feasibility; the answer from the prototypes: yes for every screen, by hand from the game's own art for the simpler screens, and with an outpainting tool for the detailed ones.

## 2. The menu screens

Each menu background is six 256x256 A1R5G5B5 tiles in `data\` (`<name>*.b16`, with `.BIN` 8-bit copies). The game draws 255x255 of each tile, so the picture is **765x510 texels**, stretched to the 4:3 area. The mod already recognises a full-screen menu by these six tiles (ROADMAP 0.2, "Screen type per frame").

| Screen | Files | Bottom HUD bar | Prototype approach |
|---|---|---|---|
| Main menu | `fe*.b16` | no | rebuilt from its own art (handle bars extended); to be revisited |
| Options | `opt*.b16` | no | rebuilt from its own art; accepted 2026-12-14 |
| Loading screen | `load1-6.b16` | no | mirrored fill + an outpainting version |
| Load/save list | `ls*.b16` | no | frame moved out, background gaps for outpainting |
| Map | `map*.b16` | yes | frame moved out |
| Quest journal | `qst*.b16` | yes | book moved out, parchment fill + outpainting version |
| Item description | `exa*.b16` | yes | ring strips; outpainting version with the old bar's gaps filled |
| Trade | `trd*.b16` | yes | mirrored edges fading to black; outpainting version is the real deliverable; a split-layout idea (V2) |
| Inventory | `inv*.b16` | yes | as trade; outpainting version with the old bar's gaps filled |
| Spell book | `mac*.b16` | yes | panel moved out; filled from its own art, no outpainting needed; two kept: V10 (as the original) and V16 (middle centred) (section 5) |
| Character | `ncof*.b16`, `ncon*.b16` | yes | outpainting only (too much detail); old bar's arcs rebuilt by copying the neighbouring trim |

## 3. The 16:9 layout used by the prototypes

- **1021x510 texels**: the 765-texel picture plus a 128-texel strip on each side (1021/510 at the game's texel shape fills 16:9). The game's picture sits at wide x + 128.
- **Screens with the bottom HUD** get the extended bar of `docs/WIDESCREEN_HUD_PLAN.md` (`dist/hud`, the shipped art) at rows 431-509, dropping bar columns 325 and 710. The old 4:3 bar's bumps above row 447 leave gaps in the art where the new bar is transparent; the prototypes fill them from the screen's own neighbouring art.
- **Panels moved out:** where a screen has a side panel (spell book, load/save frame, map frame, journal book), the prototypes move it to the screen edge and fill the gap it leaves. Its click areas then move too (section 6).
- **Outputs per version:** the wide strips and any moved-panel patch as 256x256 `.b16` pages (round-trip checked: PNG to `.b16` gives the same bytes), the 1021x510 picture, 1080p/4K previews. Outpainting versions: the picture with the area to paint transparent, 4x (4084x2040, Lanczos), 4x on black, and a white-is-paint mask.
- **Checks on every version:** pages equal the picture, alpha bit set on every texel, the game's own picture unchanged, earlier versions unchanged (SHA-1).

## 4. Where the work lives (private)

`C:\Users\ExoJag\Documents\Soulbringer-new-test-files\Widescreen_Prototypes\` (the test folder), one `<Screen>_16x9_private\` folder per screen, one subfolder per version (a change makes a new version; earlier ones stay as they were); `README.txt` there is the index and marks the current version of each screen. The scripts (`make_*.py`, `screen_b16_tool.py`, `make_outpaint_source.py`) are next to their outputs. **Made from the game's own textures: not in the repo until the feature is built**; the finished art is to ship (section 8, Q1).

## 5. The spell book (worked example, 2026-12-14)

- The orb band holds the game's **10** spell orbs (V1's 14 was wrong: a fixed number). The band's ends past them get **gold drums**: the HUD bar's own end block (`tpage74` columns 236-254, rows 16-79) beside its mirror image, set into plate cells copied from the band (V5, chosen over V6's twin tubes; V3 bars and V4 empty sockets rejected).
- The **spell slot grid** on the left is also a fixed set: no extra cells (V7's copied grid was removed in V8).
- The red art is **mirrored at the cut** (the lens the panel cut in half is completed) and the same mirrored art, cut to 128 texels and centred on the lens, fills the left strip (V10, **kept: the layout closest to the original**).
- **Two pictures:** the screen has `mac_u` and `mac_d` (red orbs, lit icons in the grid, the list's buttons and frame in orange); every version builds and checks both.
- **Middle centred (V11-V16):** in V10 the middle (slot grid and list) sits left of the screen's centre. The band's pillars repeat every 64 texels (63-65 apart, not exactly), so the middle moves seamlessly only by whole orb slots. V11 moved the list one slot (64), V12 96 (title box over a pillar, not seamless), V13 two slots (128; from V12 on the band is left as the game draws it and only the title box moves over it, since shifting the band itself moves rail details by a texel). V14 moved the slot grid with the list by the same 128 texels (the user's note: the grid belongs with the list), so the middle is centred and keeps the game's spacing. V15 put the game's own red art, not mirrored, right of the moved list, ending at the panel (which cuts the lens as in the game), and widened the left art to the 278 texels left of the grid. **V16 (kept, 2026-12-14):** the left holds one whole copy of the art, flipped, so the two sides mirror each other across the screen (lens cut by the screen's edge, as by the panel on the right), fading to black 56 texels before the grid. Click areas in V16: grid and list +128 as well as the panel.
- **Overlay check** (V10's `previews\overlay_*`): the original 4:3 screen centred over V10. The 10 orbs, the grid, the list rows and their buttons, the centre orb line up exactly. The right panel (arrows, six icon buttons, five bars, portrait frame) is drawn 128 texels further right, so its click areas must move by 128; the bottom bar's side orbs differ (only matters if the bar is clickable on this screen). The game's real click areas were not tested.

## 6. How the mod would draw them (design sketch, not started)

1. Recognise the screen by its six tiles (already done for pillarboxing).
2. Draw the game's picture at the 16:9 position and our extra pages (side strips, moved-panel patch) in own texture slots, like the extended HUD bar.
3. Move the UI that sits on a moved panel (its sprites, text and 3D models) and map the mouse for it, like `HudMouse` does for the HUD.
4. Keep `Stock`, `MaxAspect` and the pillarboxed 4:3 menus as the fallback (a setting per screen or one switch).

Phase 0 would be logging: per screen, which draw calls and click areas belong to a moved panel.

## 7. Outpainting workflow (ComfyUI + FLUX.1 Fill)

- **Sources:** each outpainting folder has the picture with the area to paint transparent, the same on black, and a white-is-paint mask, at 4x (4084x2040). FLUX works best at about 1-2 megapixels, so either 2x canvases (2042x1020) or crops of about 1024-1536 px around each gap with plenty of the game's art as context; made from the 4x sources on request.
- **Settings to start from:** load image + mask, `InpaintModelConditioning`, FLUX Fill model, guidance about 30 (Fill wants it high), 20-28 steps, denoise 1.0, mask grown and feathered a few px; a short style prompt (dark gothic fantasy game interface, ornate gold metal, deep red abstract art, painterly, 1990s PC game), nothing that invites text or figures.
- **Local on the RTX 5080 (16 GB):** fp8 (about 12 GB) or GGUF Q8/Q6 weights, `t5xxl_fp8` text encoder; Blackwell needs a PyTorch build for CUDA 12.8+ (current ComfyUI portable).
- **Back to `.b16`:** the game's own texels are pasted back over the result (the model must not change them), scaled to 1021x510, quantised to 5 bits per channel, written as pages with `screen_b16_tool.py` and the usual checks; a new version folder per result.
- **First test screen:** trade (most to paint).

## 8. Open questions for the user

- **Q1 Shipping the art. Decided (user, 2026-12-14): the actual texture files ship** (the menus' `.b16` pages, outpainted ones included), as for the widescreen HUD, whose art ships in `dist/hud/` (2026-12-06). Not a recipe built on the fly (which could not rebuild outpainted screens anyway). This is the second exception to the no-game-files rule; the art is committed only when the feature is built and the user says so.
- **Q2 Outpainting. Tool chosen (user, 2026-12-14): ComfyUI** (the user has a Comfy subscription; a local install on the user's RTX 5080 is the alternative) **with FLUX.1 Fill.** Still open: the output licence (FLUX.1 Fill [dev] weights are under a non-commercial licence, check its terms for shipped outputs; FLUX.1 Fill [pro] through the API is cleared for commercial use) and the subscription's terms for uploaded game art and generated output. ComfyUI can be connected to Claude Code (the user's finding, to set up in a new session). Section 7 has the workflow.
- **Q3 Order.** Which screen first in the mod; the main menu is to be revisited first.
- **Q4 Click areas.** Confirm in game which screens' panels are clickable and whether the bottom bar is clickable on menu screens.
- **Q5 Spell book layout.** V10 (as the original) or V16 (middle centred): both kept; V16 moves more click areas.
