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
| Spell book | `mac*.b16` | yes | panel moved out; filled from its own art, no outpainting needed (section 5) |
| Character | `ncof*.b16`, `ncon*.b16` | yes | outpainting only (too much detail); old bar's arcs rebuilt by copying the neighbouring trim |

## 3. The 16:9 layout used by the prototypes

- **1021x510 texels**: the 765-texel picture plus a 128-texel strip on each side (1021/510 at the game's texel shape fills 16:9). The game's picture sits at wide x + 128.
- **Screens with the bottom HUD** get the extended bar of `docs/WIDESCREEN_HUD_PLAN.md` (`dist/hud`, the shipped art) at rows 431-509, dropping bar columns 325 and 710. The old 4:3 bar's bumps above row 447 leave gaps in the art where the new bar is transparent; the prototypes fill them from the screen's own neighbouring art.
- **Panels moved out:** where a screen has a side panel (spell book, load/save frame, map frame, journal book), the prototypes move it to the screen edge and fill the gap it leaves. Its click areas then move too (section 6).
- **Outputs per version:** the wide strips and any moved-panel patch as 256x256 `.b16` pages (round-trip checked: PNG to `.b16` gives the same bytes), the 1021x510 picture, 1080p/4K previews. Outpainting versions: the picture with the area to paint transparent, 4x (4084x2040, Lanczos), 4x on black, and a white-is-paint mask.
- **Checks on every version:** pages equal the picture, alpha bit set on every texel, the game's own picture unchanged, earlier versions unchanged (SHA-1).

## 4. Where the work lives (private)

`C:\Users\ExoJag\Documents\Soulbringer-new-test-files\Widescreen_Prototypes\` (the test folder), one `<Screen>_16x9_private\` folder per screen, one subfolder per version (a change makes a new version; earlier ones stay as they were); `README.txt` there is the index and marks the current version of each screen. The scripts (`make_*.py`, `screen_b16_tool.py`, `make_outpaint_source.py`) are next to their outputs. **Made from the game's own textures: not in the repo, not shipped** (section 7).

## 5. The spell book (worked example, 2026-12-14)

- The orb band holds the game's **10** spell orbs (V1's 14 was wrong: a fixed number). The band's ends past them get **gold drums**: the HUD bar's own end block (`tpage74` columns 236-254, rows 16-79) beside its mirror image, set into plate cells copied from the band (V5, chosen over V6's twin tubes; V3 bars and V4 empty sockets rejected).
- The **spell slot grid** on the left is also a fixed set: no extra cells (V7's copied grid was removed in V8).
- The red art is **mirrored at the cut** (the lens the panel cut in half is completed) and the same mirrored art, cut to 128 texels and centred on the lens, fills the left strip (V10, current).
- **Overlay check** (V10's `previews\overlay_*`): the original 4:3 screen centred over V10. The 10 orbs, the grid, the list rows and their buttons, the centre orb line up exactly. The right panel (arrows, six icon buttons, five bars, portrait frame) is drawn 128 texels further right, so its click areas must move by 128; the bottom bar's side orbs differ (only matters if the bar is clickable on this screen). The game's real click areas were not tested.

## 6. How the mod would draw them (design sketch, not started)

1. Recognise the screen by its six tiles (already done for pillarboxing).
2. Draw the game's picture at the 16:9 position and our extra pages (side strips, moved-panel patch) in own texture slots, like the extended HUD bar.
3. Move the UI that sits on a moved panel (its sprites, text and 3D models) and map the mouse for it, like `HudMouse` does for the HUD.
4. Keep `Stock`, `MaxAspect` and the pillarboxed 4:3 menus as the fallback (a setting per screen or one switch).

Phase 0 would be logging: per screen, which draw calls and click areas belong to a moved panel.

## 7. Open questions for the user

- **Q1 Shipping the art.** The no-game-files rule has one exception, the widescreen HUD art. Menu art is the same kind (game texels rearranged); outpainted art is partly generated. Ship it, ship only a recipe (like the HUD's column map), or keep it private?
- **Q2 Outpainting.** Which tool, and whether its output may be shipped.
- **Q3 Order.** Which screen first in the mod; the main menu is to be revisited first.
- **Q4 Click areas.** Confirm in game which screens' panels are clickable and whether the bottom bar is clickable on menu screens.
