# CLAUDE.md

Working notes for AI-assisted development of Soulbringer Modern. Read this first; details live in `docs/`.

## What this is

A drop-in proxy for Soulbringer's renderer plug-in `D3d7Lib.dll` (Stealth engine, 2000). It forwards all 76 cdecl exports to the original (`D3d7Lib_orig.dll`), patches the running exe in memory (widescreen), and re-places UI vertices before the renderer draws them (menus pillarboxed at 4:3, HUD layouts, aspect cap). No game files are shipped or modified on disk.

Target exe: `SoulbringeVCnoeax.exe` (GOG build, also sold on Steam). All addresses in the docs are for that file.

## Layout

| Path | Contents |
|---|---|
| `src/soulbringer_modern.c` | DLL: config, widescreen patch, forwarding hooks (`hook_pre`/`hook_post`), debug log, `DllMain` |
| `src/ui_layout.inc` | layout logic (shared with the test harness) |
| `src/hover_log.inc` | debug log: cursor, tooltips/labels, text, world under the cursor |
| `src/dinput_mouse.inc` | DirectInput mouse vtable patch: HUD mouse mapping (`HudMouse`, always on with the layout) and gameplay clicks for the log |
| `src/text_decode.inc` | debug: decodes drawn glyph batches back into text using the game's fonts (`data\*.fnt`) |
| `src/font_places.inc` | text sizes: the `[Text]` settings table `ts_key` (item -> category All -> Size; font kinds; items' places) and per-place copies of a shared font (site table, deep copy, refresh on reload, spacing, `fp_pct`, `[PlaceTextScale]` developer override); plain C, shared with the harness; the imm32 redirects and the `place:` log are in `soulbringer_modern.c` |
| `src/ttf_name.inc` | face name (name ID 1) and weight (OS/2) of a font file, for `[Fonts] Names` / `Menu` = `<file>`; plain C, shared with the harness |
| `src/text_scale.inc` | `[Debug] TextHook`: game-side text scaling (font metrics after load, texel rewrite at add glyph, spacing setter); shared with the harness |
| `src/font_probe.inc` | debug, read only: font texture pages 0x4E–0x51 (create/upload records, index and converted-surface dumps, palette, checksums, `IsLost`, other slots' formats) |
| `src/font_pages.inc` | HD fonts: k× A8R8G8B8 font pages, glyph redraw from coverage bitmaps, font colours, `.fnt` cells (plain C, shared with `tests/fonts/`; included by the DLL) |
| `src/font_hd.inc` | HD fonts in the game (on whenever `[Fonts]` redraws a font): font slots 0x4E–0x51 created k× in A8R8G8B8, uploads enlarged (argument swaps at CreateTexture/OverWriteTexture, renderer-build byte check); GDI redraw into the locked surfaces (`fpg_config` maps the `[Fonts]` choices) |
| `dist/fonts/` | `Cardo-Bold.ttf`, `Montserrat-ExtraBold.ttf`, `SoulbringerUncial-Regular.ttf` (Eagle Lake with lining figures, made by `tools/make_menu_font.py` from `EagleLake-Regular.ttf`, which is kept as its source and not shipped), `MedievalSharp-Regular.ttf`, `SoulbringerText-Regular.ttf` (Soulbringer Text: the user's upscaled outline version of the game's text font, OFL; default for names, tooltips and journal) + their OFL texts (never bundle a font without a licence that allows it, e.g. Morris Roman (`MenuFont=Custom`) and Procopius (`NameFont=Custom`): private use only), packed into `SoulbringerModern\fonts\` by `make_release.sh` |
| `src/eax_notice.inc` | EAX check ([Debug] EaxNotice): reads `[0x3671FC4]` bit 0, `[0x3672740]`, region `[0x34FA158]` (code bytes checked), finds DSOAL; `eax:` log lines; 10-second message drawn from its own texture slot `0xF0` (created inside the game's texture creation, written with `fpg_write_pixels`, one quad in the text bucket at EndFrame); plain-C part tested by `tests/eax/test_eax_notice.c` |
| `src/screenshot.inc` | debug: `ScreenshotKey` (F11) saves a BMP to `Screenshots\` plus a frame capture of the same frame; GDI loaded at runtime |
| `src/gen_stubs.py`, `src/exports.txt`, `src/imports/*.def` | export stubs and import libs (no Windows SDK) |
| `dist/` | install/uninstall scripts, ini, README.txt shipped in the zip |
| `third_party/ddrawcompat/` | DDrawCompat v0.7.2 `ddraw.dll` (Win32, unmodified, 0BSD; user's decision 2026-11-28), `LICENSE.txt`, `README.md` (version, SHA-256, how to update); packed into `SoulbringerModern\ddrawcompat\`, installed by `install.bat` only where the game folder has no `ddraw.dll` (marker `SoulbringerModern\ddrawcompat.installed`; `noddraw`) |
| `third_party/dsoal/` | DSOAL `dsound.dll` + OpenAL Soft `dsoal-aldrv.dll` (Win32, unmodified, LGPL; user's decision 2026-11-28 to commit them), `Documentation/` (licences, version files with the commit ids), `README.md` (version, SHA-256, how to update); packed by `make_release.sh`, installed by `install.bat` (marker `SoulbringerModern\dsoal.installed`; a `dsound.dll` already there, even an identical one, is the player's: never replaced or removed), source attached to releases by the workflow; replay test "dsoal bundle" |
| `tests/replay/` | harness (includes `ui_layout.inc`) + `replay.py` |
| `tests/data/` | recorded sessions (coordinates and IDs only, no game assets) |
| `src/texture_log.inc` | HD textures phase 0 (TEXTURE_LOADER_PLAN section 6): `[Debug] TextureLog` (FNV-1a 64 of every upload of an ordinary 8/16-bit slot = the HD pack's name, `texture: new` and `texture class:` lines from the slot's draws by rhw, `memory:` lines from a `VirtualQuery` walk, D3D7 texture limits via `GetCaps`), `TextureDump` (`SoulbringerModern\texture_dump\<hash>.raw`, `index.txt`, palettes); never touches slots 0x4E-0x51 and 0xF0; plain-C part tested by `tests/textures/test_texture_log.c` |
| `src/texture_hd.inc` | HD textures phase 1, the loader (TEXTURE_LOADER_PLAN section 4): `[Textures] Interface`/`World`/`CacheMB`, `[Debug] TexturePackDir`/`TextureReserveMB`; at `BeginTextureCreation` the pack index, the interface list, the file pool (2 MB blocks, allocated once) and the slot budget; ordinary slots get a 4x descriptor; at upload the pack file (pool, least recently used) or the original enlarged 4x into one shared buffer; renderer record checked before each swap; `[Textures] Compress=1` (experimental, off): slots created as DXT1 (surface code 0x10000), every upload compressed (`dx_from_1555`/`dx_from_8` for HD files, `dx_from_small` for originals: solid blocks) and written by `tdx_write` (texture_dxt.inc), the renderer's `OverWriteTexture` replaced by `th_skip` (the game ignores its result), pool blocks 512 KB; upload timing (`upload time:` lines, QueryPerformanceCounter) in texture_log.inc; called from `tl_hook` (texture_log.inc), plain-C part (`th_*`) tested by `tests/textures/test_texture_log.c` |
| `src/texture_dxt.inc` | `[Debug] TextureDxtTest` (developer test, not in the shipped ini): can HD slots be DXT1 (512 KB instead of 2 MB per 1024² surface)? Creates slots `0xF1` (surface code 0x10000, DXT1) and `0xF2` (A1R5G5B5) inside the game's texture creation, writes the HD main-menu tile into both (DXT1 by our encoder: lock, write blocks, `IDirect3DDevice7::Load`), draws them side by side at the top left for 20 s, logs record, surface format, lock/Load results and committed memory; plain-C DXT1 encoder/decoder `dx_*` tested by `tests/textures/test_texture_log.c` |
| `dist/textures_interface.txt` | the menu/HUD texture hashes for `[Textures] Interface` (made by `tools/texture_classes.py` from the game's file names and two sessions' draw classes; hashes and file names only), packed into `SoulbringerModern\` |
| `tools/texture_classes.py` | hashes the game's texture files and sorts them into interface / world / unsure by name; `--log` compares with a session's `texture class:` lines, `--pack` counts the logged textures an HD pack has, `--write` writes `textures_interface.txt` (hashes and file names only) |
| `tools/sbm_log.py` | log reader |
| `tools/font_preview.py` | HD fonts step 2: renders a TrueType face into the font pages (through `tests/fonts/test_font_pages.c`) and writes preview images |
| `tools/font_surface.py` | renders/checks `SBM_fontsurf_*.raw` against the index dumps and palette (`--selftest`) |
| `tools/credits_font_preview.py` | credits font (`CreditsFont`): cred from Soulbringer Credits through `test_font_pages credits`, preview original vs redrawn at 280 % |
| `tools/number_font_preview.py` | combat numbers (`NumberFont`): numr/numg from Montserrat ExtraBold through `test_font_pages numbers`, preview original vs redrawn at 250/400/600 % |
| `tools/ui_font_preview.py` | interface font (`InterfaceFont`): layer previews of a face in the 16xY/16xB/16xX rectangles (through `test_font_pages ui`) |
| `tools/menu_font_preview.py` | menu font (`MenuFont`): own-cells layout check for magc (with phil/hbut) through `test_font_pages layout`, and menu-word previews next to the original letters |
| `tools/make_menu_font.py` | builds `dist/fonts/SoulbringerUncial-Regular.ttf` from `EagleLake-Regular.ttf` (lining figures, renamed) |
| `tests/fonts/test_font_pages.c` | offline tests of `font_pages.inc`: `selftest`, `layout` (own cells), `ui` (interface layers) |
| `docs/DEVLOG.md` | reverse-engineering log: every finding, address and decision, dated |
| `docs/RENDERER_API.md` | renderer interface, draw callers, engine addresses |
| `docs/ROADMAP.md` | plan and agreed order |
| `docs/TEXT_SCALING_PLAN.md` | detailed plan for step 3 (readable text): findings, design, phases, tests, risks |
| `docs/HD_FONTS_PLAN.md` | legible letters: redraw `phil`/`hbut` (Cardo), the interface font (Montserrat ExtraBold) and `magc` (Eagle Lake) into larger font pages; step table with the user's input per step (living plan) |
| `docs/TEXT_SPACE_LINES.md` | report (2026-11-30): white lines above/below wrapped text = the game's space quads (material 0, 1/16 px tall), fix implemented (collapse material-0 text quads in `ui_flush`, `[Debug] HideSpaceQuads=1`, test "space quads"), how to go back; letter-spacing analysis (interface font in original rectangles) |
| `docs/WINDOWS_XP.md` | notes (2026-12-01, to revisit): could the mod run on XP; PE headers and imports of our DLL, DDrawCompat, DSOAL/OpenAL Soft and the game; what it would take (`-subsystem:windows,5.01`, installer skips the bundled tools on XP); test checklist; open questions. Not tested |
| `docs/TEXTURE_LOADER_PLAN.md` | plan (2026-12-01, nothing built): HD replacement textures, compatible with the Nexus Mods texture pack (`hd\`/`hd_b16\<FNV-1a 64>.raw`, 4×); analysis of that mod's proxy, its shortcomings, our design (`[Textures]`), phases, tests, open questions |
| `docs/OWN_TEXTURE_PACK_PLAN.md` | plan (2026-12-01, nothing built): our own HD texture pack, built from the player's game: capture (data files + runtime dump), manifest of hashes (committed, no pixels), upscale pipeline `tools/hdpack/`, review, phases; HD textures themselves are never committed |
| `docs/KNOWN_CRASHES.md` | every game crash seen while play-testing (user, 2026-12-01: record all of them): how to record one (time, place, save, Windows' Application Error via PowerShell, the session log), an entry template, and the entries; #1 `ai.dll` + `0x32B54` (pathfinding reads a freed node at the Guard Captain's conversation; GOG's `patch.dll` AI fix incomplete; a guard proposed, not built) |
| `docs/LARGE_ADDRESS_AWARE.md` | notes (2026-12-01, not planned): 4 GB address space through the exe's large-address-aware bit; header facts, installer sketch, risks, forced-high-address test. Nothing changed |
| `docs/branding/` | README banner: `banner.svg` (original artwork, no game art; lettering in the bundled Soulbringer Uncial / Soulbringer Text), rendered to `docs/banner.png` (2560 x 640) by `tools/render_branding.py` (headless Edge, fonts from `dist/fonts`); see its README |

## Build and test

```sh
./build.sh                         # -> build/D3d7Lib.dll (clang -target i686-pc-windows-msvc, lld-link, no CRT); PYTHON=python if there is no python3
CC=clang python3 tests/replay/replay.py   # must print ALL PASSED (CC = a native C compiler, default cc)
./make_release.sh                  # -> release/SoulbringerModern-<SBM_VERSION>.zip
```

Run the replay after every change to `ui_layout.inc` or `hover_log.inc`. The harness has stand-ins for everything the DLL provides (`LOG`, `GetAsyncKeyState`, DirectInput globals…); add a stand-in when `ui_layout.inc` starts using something new.

## Settings (since 2026-11-28)

The ini is organised by area: `[Display]`, `[Interface]`, `[Text]` + `[Text.Menus]` / `[Text.Screens]` / `[Text.Game]`, `[Fonts]`, `[Textures]` (HD textures, texture-work branch: `Interface`, `World`, `CacheMB`, `Compress`; read in `th_config`, texture_hd.inc), `[Debug]` (shipped `dist/SoulbringerModern.ini`; read in `init()` in `soulbringer_modern.c`, text sizes in `fp_config` from `ts_key`). Rules:
- A new text size is a row in `ts_key` (section, key, parent, kind, place kind, places), added to the shipped ini as `<Key>=0` in its section; the replay test "text settings" checks both. No per-font-kind keys in the ini: kinds stay internal.
- A new font choice goes into `[Fonts]` with plain names (`ini_pick` value list), empty = follow `All`. Font-texture plumbing turns on by itself; don't add switches for it.
- **Every new setting is classified for `[Debug] Stock`** (user, 2026-12-01: Stock must give the game as shipped): one that changes the picture is switched off in the Stock block of `init()` (or where it is read, with `g_cfgStock`); one that only matters while such a feature is on, or only records/measures, is listed as such in `stock_test` (tests/replay/replay.py). The test fails for any setting the DLL reads that is in none of its lists.
- Troubleshooting and developer switches live in `[Debug]` only. The text hook is always on (`[Debug] TextHook=0` only to troubleshoot).
- Old keys are not read (user's decision): when renaming, convert the user's ini on the PC and note the mapping in DEVLOG.
- Later: an in-game settings menu on a function key (ROADMAP 0.4); keep settings table-driven so it can list them.

## Code rules

- **No C runtime.** Only kernel32/user32 imports listed in `src/imports/*.def`; add the decorated name there when using a new API. Debug-only APIs from other DLLs (GDI for screenshots) are loaded at runtime with `GetProcAddress`, so the import table stays the same.
- **Stack:** built with `-mno-stack-arg-probe` (no `__chkstk`). Keep large locals in `__attribute__((noinline))` helpers so `hook_pre` stays small.
- Log lines end in `\r\n` (C escape, not a literal backslash). Floats go through `ftoa()`.
- Everything runs on the game's main thread; `hook_pre` returns early on other threads.
- Debug-only features stay behind `g_cfgLog` (`[Debug] Log=1`).

## Safety rules (learned the hard way)

- **The renderer DLL is loaded twice** (hardware check, then for real). Anything patched into the game or another DLL must be restored in `DllMain` detach, or the game calls into an unloaded DLL (0.1.0 crash). Recognise and re-point leftovers of our own patches.
- **Verify original bytes before any code patch**; skip the patch if they don't match.
- **DirectInput:** never replace an object's vtable pointer (DirectInput validates it; the game crashed after the intro). Patch entries in the existing vtable with `VirtualProtect`, filter by device pointer, restore on unload. DIDEVTYPE: mouse = 2, keyboard = 3.
- **UI vs world:** classify by `rhw` (`< 0.1` = world), never `z == 0`.
- **Menu vs gameplay** is decided from the current frame only (the 6-tile menu background); gameplay flushes the HUD before the world.
- The gameplay cursor and its tooltips are only moved by the HUD mouse offset (real − game x, `g_hmDX`); over the world that is 0. The game cursor lives at `0x3559114` and is filled by DirectInput in place.

## Testing on the user's PC

- Test folder: `C:\Users\ExoJag\Documents\soulbringer-testfiles\` (a copy of the game): only for deploying builds and reading logs, screenshots and captures. The one real repo is `C:\Users\ExoJag\Documents\soulbringer-github\soulbringer-modern\`. Ignore the old repo copies in the test folder (`soulbringer-testfiles\soulbringer-modern\` and the 2026-11-28 snapshot `soulbringer-modern-upload\`): they are out of date, so never read, edit or build there.
- Deploy `build/D3d7Lib.dll` to **both** the game root and `data\Stealth\Render\` (next to `D3d7Lib_orig.dll`). The game must be closed (the DLL is locked while it runs).
- Copy through a **new, uniquely named** staged file each time (a reused name can send a stale copy), then **re-stage and compare SHA-1** of both deployed copies.
- Logs appear in the game root as `SoulbringerModern_<exe>_<pid>.log`; the largest recent one is the real session (small ones are launcher/probe loads).
- Test monitor: 3840×2160 (16:9). Ultrawide is untested; say so when publishing `MaxAspect`.
- Game data (fonts, textures, page dumps) is never committed; tests read it through `SBM_FONT_DIR` / `SBM_GAME_DIR`. Exception planned for HD fonts: **Cardo Bold** (`Cardo-Bold.ttf`, SIL Open Font License, the chosen face) may be committed and shipped, with its licence text; the same applies to an alternative OFL face if the choice changes.
- `docs/HD_FONTS_PLAN.md` section 5 is a **living plan**: update its step table (status, user input, exit checks, changed fallbacks) after every step or finding.
- The user plays and reports; prefer automatic logging over asking them to press keys. For HUD/button work, ask for F11 screenshots (`Screenshots\SBM_<pid>_<n>.bmp`); each one is paired with `FRAME CAPTURE <marker>` in the log via its `event: screenshot` line.

## Docs to keep current with every change

`CHANGELOG.md` (under the next version), `docs/DEVLOG.md` (dated entry: finding, fix, test), `docs/ROADMAP.md` (tick boxes), the plan being worked on (`docs/TEXT_SCALING_PLAN.md`, `docs/HD_FONTS_PLAN.md`), `docs/RENDERER_API.md` (new renderer facts), `README.md` (features, install, settings table, troubleshooting, known issues; kept short for players, details belong in the ini and docs/), `tests/README.md`, `dist/SoulbringerModern.ini` comments, `dist/README.txt`. Bump `SBM_VERSION` when releasing.

## Agreed order (2026-11-21)

**Target (user, 2026-11-21): 3840×2160 at 16:9 first.** Everything is designed to follow the screen size, but play-testing, defaults and polish aim at 4K 16:9. Other resolutions (1080p, 1440p, 16:10) are a deferred test pass (ROADMAP "Later: resolution pass"); wider than 16:10 is not a focus. Don't ask the user to test other resolutions until 4K is done.

1. HUD layout options (done)
2. HUD hover/click mapping: `HudMouse` done, play-tested at 4K with split and right
3. Text scaling: fonts, tooltip/label boxes, margins and cursor offsets together (`TextScale`); phases 1–2 done, phase 3 built behind `[Debug] TextHook=1`, one size per kind of text since 2026-11-23 (`[UI] JournalTextScale`, `Tooltip…`, `Menu…`, `Interface…`, `Name…`, `Number…`, `CreditsTextScale`, by font; font map in TEXT_SCALING_PLAN section 3); next: HD font pages, `phil`/`hbut` redrawn in Cardo, `magc` enlarged only, `16xY`/`16xB` later; steps 1/1b done: font surfaces are A1R5G5B5 today, the renderer offers A8R8G8B8 (code 0x80) for them; step 2 done, face **Cardo Bold** chosen for phil and hbut (other faces listed as options in the plan); step 3 done (512² A8R8G8B8 font slots, `[Debug] FontPages=1`, checked in game 22:39); step 4 done 2026-11-23 (GDI redraw into the surface + `IDirect3DDevice7::Load` of the renderer's cached copy, `[Debug] FontRedraw=phil,hbut`); step 5 started 2026-11-23: own metrics for phil/hbut (`[Debug] FontOwnMetrics=1`, new cells packed into free page space, spacing/kerning 0) checked in game; alt-tab confirmed; tooltip boxes kept off the cursor, cursor-tooltip text recognised by font (hbut, mgrn, mred); **now: per-place sizes for shared fonts (TEXT_SCALING_PLAN phase 5b)**: static analysis done 2026-11-23 (text object `+0x208` = its font; per place a copy of the font object, the place's `mov reg,[0x35565DC]` redirected to it; DEVLOG "per-place fonts"); logging build done 2026-11-23 (`[Debug] FontPlaces=1`); every 16xy place mapped (sessions 27032, 22252, 10752; 38 sites); goal agreed 2026-11-24: every font controlled per place (menu font for main menu vs. conversations, etc.); step 1 done 2026-11-24 (magc/hbut/mgrn/mred sites added, 92 places, build `a8793d49`; sessions 2026-11-26 named the main menu, save list, tooltip and NPC-name places); 16xb/16xx sites added 2026-11-26 (HUD selected move label etc., 98 places); step 2 done 2026-11-26 (per-place sizes `[PlaceTextScale]` `<site>=<pct>`, 0 = the kind's, build `701a3b62`); step 4 first part done 2026-11-26 (10 settings named by screen in `[UI]`, `fp_group`; place names by load site `fp_load`; address list `[PlaceTextScale]` only a hidden developer override); auto-fit fix 2026-11-26 (enlarged mode-2 labels kept on one line: hook after `0x411634`, `tx_autofit_choice`; to confirm in game on options, stats, HUD column); quit dialog places found (magc `6549BF`/`654D5D`/`6550E3`, `66569A`/`665A36`/`665DBA`); interface font redrawn 2026-11-26 (`[UI] InterfaceFont`, Montserrat ExtraBold in layers, original rectangles; `fpg_glyph_layers`); menu font redrawn 2026-11-26 (`[UI] MenuFont=EagleLake | MedievalSharp | Custom | 0`, own cells for magc, own metrics generalised to phil/hbut/magc; Eagle Lake shipped as "Soulbringer Uncial" with lining figures, `tools/make_menu_font.py`; Morris Roman private only); checked by the user 2026-11-26 ("looks pretty good"); copyright line kept at the bottom right (`0x666143`) and save-list date limit scaled (`0x645ED4`) 2026-11-26 (build `93bd4461`); confirmed; name font 2026-11-26 (`[UI] NameFont=Custom` for mgrn/mred, own cells, five own-cells fonts now; default `NameFont=Text` = the bundled Soulbringer Text; `Custom` = `[Debug] NameFontFace/File`, e.g. Procopius, private, never bundle it); tooltip and journal fonts from the same face (`[UI] TooltipFont`, `JournalFont` = `Text | Original | Cardo`, override FontRedraw; hbut = mgrn = mred letters, phil one pixel larger); face renamed 2026-11-26 to **Soulbringer Text** (`SoulbringerText-Regular.ttf`, ini value `Text`, `Mgrn` still accepted); **next: check journal, names and tooltips in game (Text vs Original), then the ini simplification pass the user asked for**, then phase 5b step 3, one naming session (conversations, quit dialog, messages still unseen) with first per-screen sizes, then add `ConversationTextScale` etc.; the shared text-object pool `0x1E4AF64` (stack counts) needs per-entry fonts, deferred; UI 3D models scaled to the 4:3 area (2026-11-24, confirmed); then redrawing `mgrn`/`mred` (`docs/TEXT_SCALING_PLAN.md`, `docs/HD_FONTS_PLAN.md`)
4. Conversation screen: started 2026-11-26 (portrait square at the top right, dialogue box follows it, portrait held in the frames the game skips at line changes; build `3a1e36f0`, confirmed; 2026-11-27: `[UI] ConversationTextScale` (`6800EF` dialogue, `68017B` choices) and the menu font's loose spacing fixed (`FpgStyle.edgeClip` for magc: the outline no longer condenses the letters); confirmed by the user at 300% (build `612c2792`); the choice list stays at the top left (user); quit dialog sizing parked by the user (ROADMAP)); credits screen parked (user); combat numbers numr/numg redrawn from Montserrat ExtraBold 2026-11-27 (`[UI] NumberFont=Montserrat`, build `bae57729`, user: "looks good"); street-talk portrait (guards, no letterbox) squared 2026-11-27 (build `d3f7cab0`, user: "working"); quest message re-centred (build `b75ad38d`, user: fixed); credits font cred from the user's upscale "Soulbringer Credits" (`[UI] CreditsFont=Credits`, build `d10d8288`, user: working)
   ini simplified 2026-11-28 (sections by area, text sizes by category, `[Fonts] All`, text hook always on; DEVLOG "settings file simplified"); open 0.2 items on hold until the user's playthrough (ROADMAP 0.2 "On hold", 2026-11-28); clean upload folder `soulbringer-modern-upload` made the same day
5. 0.2.0 release
6. 0.3 stability: document `patch.dll`; frame cap is DDrawCompat's job (game runs too fast above 60 FPS; finding the per-frame steps is a possible proxy fix, interpolation is out of scope: ROADMAP); alt-tab
7. Polish
8. EAX via DSOAL: **done 2026-11-30** (moved up by the user 2026-11-28): DSOAL and DDrawCompat bundled in `third_party/`, EAX check `[Debug] EaxNotice`, proven end to end with a DSOAL level-4 log (DEVLOG "EAX proven end to end"). Optional leftovers in ROADMAP 0.5. Next: back to the 0.2 playthrough items and the 0.2.0 release
9. HUD skins: someday (roadmap "Later")
10. HD textures (user, 2026-12-01, camera zoom on hold; branch `texture-work`): phase 0 measuring and dump done, phase 1 loader done and play-tested, phase 2 memory mostly built, **compressed HD textures (DXT1) built as an experimental option** (`[Textures] Compress`, off by default until the user has tested more); the user now play-tests through the game and records every crash in `docs/KNOWN_CRASHES.md` (fixes only on request). Plans: TEXTURE_LOADER_PLAN (status and results 6a/6b), OWN_TEXTURE_PACK_PLAN, LARGE_ADDRESS_AWARE (not planned)

## Versioning and releases

Semantic versioning; `-dev` suffix between releases, `-beta.N` for test builds. Release: set `SBM_VERSION`, update CHANGELOG, push the tag `v<SBM_VERSION>`; GitHub Actions (`.github/workflows/build.yml`) builds, runs the offline tests and creates a **draft** release with the zip (pre-release when the version has a suffix; notes from `docs/release-notes/<SBM_VERSION>.md`, a short hand-written summary (install, major changes, known issues; the user found the full CHANGELOG section too long, 2026-11-28), plus a link to CHANGELOG.md at the tag; write it before tagging); the user publishes it. The workflow fails on a tag that differs from `SBM_VERSION`. Every push to `main` is built too (zip as a workflow artifact). `release/` is not committed. Zips built locally for testing are copied to `C:\Users\ExoJag\Documents\soulbringer-github\` (user, 2026-11-28). 0.1.0 is withdrawn (crash); 0.1.1 is the last full release (not on the Releases page); 0.2.0-beta.1 (2026-11-28) is the first build released through Actions; 0.2.0-beta.2 (2026-12-01): EAX with bundled DSOAL, bundled DDrawCompat, player portrait and space-line fixes, the runtime check.
