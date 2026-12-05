# Development log

Reverse-engineering notes for Soulbringer Modern. Every address, what it does, and how it was confirmed. All addresses are virtual addresses in the process (image base `0x400000` for the exe, `0x10000000` for the renderer DLL).

Target build: the GOG release, which is also what Steam ships.

- `SoulbringeVCnoeax.exe` SHA-256 `4816ee96…c304` (no-EAX build, the one the GOG launcher starts with `EAX=0`)
- `SoulbringeVC.exe` SHA-256 `57c2d217…75e9` (EAX build; different binary, but the patched function and globals are identical, verified by diffing the disassembly)

---

## 2026-11-19: Survey of the install

**Process chain**

- `Soulbringer.exe` (200 KB): a small launcher from 2000. It reads `data\devopt.ini` and the GOG `LauncherConfig.ini`, enumerates renderers by calling `Detect` in them, then starts `SoulbringeVC.exe` or `SoulbringeVCnoeax.exe`.
- `patch.dll`: GOG's 2012 compatibility layer. The game exe's import table was edited so it imports DirectDraw from `PATCH.DLL` instead of `DDRAW.DLL`. The renderer DLL also imports from `PATCH.dll`. It reads `...\GOG\SoulBringer\Config.ini` (only reads, never writes; defaults when the file is absent). Options seen in its strings: `ScaleMode`, `WindowWidth`/`WindowHeight`, `FrameLength`, `Windowed`, `ReverseMouse`, `MouseCamera`, `WrapInput`, `SkipIntro`, `SkipAiFix`, `SkipAiFix2`. It also touches `binkw32.dll` (`data\BINKW32.DLL_org` backup exists), `data\ai.dll`, WINMM and DirectInput.
- `ddraw.dll`: DDrawCompat v0.7.2, the user's addition. `patch.dll` forwards to it.

**Launcher config** (`GOG\SoulBringer\LauncherConfig.ini`): `Device=6`, `GraphicsMode=27` (an index into the renderer's mode table; the same value is stored in `data\devopt.ini`), `EAX=0`, `TexelCenter=0`.

**Renderer plug-ins**: `data\Stealth\Render\` has `D3d6Lib.dll`, `D3d7Lib.dll` and `sft8lib.dll` (software). A byte-identical `D3d7Lib.dll` also sits in the game root, and **that root copy is the one the game loads**: `LoadLibrary("D3d7Lib.dll")` searches the exe folder first. The exe also has name slots for `D3d8Lib`, `OGLLib` and `Pvr1Lib`, which were never shipped.

**CPU math DLLs** (`base`, `pentium`, `katmai`, `3DNow`): generic vector and matrix math only (`PM_MatMult`, `PS_Normalise`…). No projection code.

## 2026-11-19: Renderer interface

- Loader at `0x694D50` resolves the 76 exports by name with `GetProcAddress` into a function table inside the renderer object. The object pointer lives at **`[0x35767D4]`**. Call sites look like `mov eax,[0x35767D4]; call [eax+offset]`. The full table is in [RENDERER_API.md](RENDERER_API.md).
- **The game never calls `SetViewToScreenTransform`, `SetWorldToViewTransform` or `SetLocalToWorldTransform`.** All 3D transformation and projection is done on the CPU in the exe. The renderer only receives screen-space vertices, so widescreen can't be fixed by changing a matrix at the API boundary.
- `AddTri(bucket, material, nTris, ptr)` returns a pointer to `3*nTris` vertices that the game then fills. `CommitTri` submits them. The vertex layout is `D3DFVF_XYZRHW|DIFFUSE|SPECULAR|TEX1`, 32 bytes: `x, y, z, rhw, diffuse, specular, u, v`. Screen y is written as `screenH - y`.
- All exports are `cdecl`.

## 2026-11-19: Screen globals and mode selection

- `0x367370C` = screen width, `0x3673708` = screen height (int). Both are set at `0x597481`/`0x597494` from the renderer's mode table (`renderer->+0xC->+0xAC`, entries of `0x3C` bytes, `+0` width, `+4` height). The two globals are referenced about 2,400 times.
- `0x5972D9` calls `OpenMode`. The fallback mode picker prefers a 16-bit 640×400 mode. The selected mode index is at `0x6B86D4`.

## 2026-11-20: Logging proxy (proxy builds v1 to v2)

The proxy logs each renderer call together with its caller address, and the screen-space bounding box of the vertices written after each `Add*` call.

- v1 lost its log: the game loads the renderer twice (once for `Detect`, then for real), and the second load couldn't reopen a log file that hadn't been closed. Fixed in v2 by appending and closing the file on `DLL_PROCESS_DETACH`.
- **Mode table on the test PC:** 28 modes. GOG's patch exposes modern resolutions up to 3840×2160. `GraphicsMode=27` is **3840×2160×32**, and the exe globals read `width=3840 height=2160`. **The game already renders at native resolution.** The stretching comes purely from the projection.
- About 63 FPS (314 frames per 5 s). The frame boundary is `StartScene`/`StartFrame` … `EndFrame`/`EndScene`. `FlipScene` is not called.

**2D draw sources** (vertices with `z=0, rhw=1`):

| Caller (return address) | What it draws |
|---|---|
| `0x004B686A` | 8 large tiles covering 0..3840 × 0..2160: full-screen overlay art (HUD frame in game, backgrounds in menus) |
| `0x004A9195` | Panels and icons, x 165..3670, mostly in the lower half: HUD panels |
| `0x0042B0BC` | Many tiny quads; in game a column at x≈3490..3552: the font/text renderer |
| `0x00456ABD` | A 38×28 sprite that moves in menus: the mouse cursor |
| `0x0053E5BB` | Small element, rhw 0.33, menus only |

**3D world draw routines** (they copy already-projected vertices): `0x0042C76B`, `0x0043B4F1`, `0x0048EA4B`, `0x0048F2D8`, `0x0050E8F1`, `0x0050ED97`, `0x0050EFE6`. Also `0x0041E4F5`, `0x0048ECAB`, `0x0048EEEB`, `0x0055950E` (effects, particles, sky).

## 2026-11-20: Projection, and the widescreen fix

Tracing back from the world routines (`0x50EF70` reads projected records with stride `0x18`: x, y, depth) leads to the terrain transform at `0x50F7xx`/`0x50FA80`:

```
x_screen = (row0 · v + 0x2092EF0) * p + cx      ; row0 = 0x2092EE4..EEC, cx = [0x2A98704]
y_screen = (row1 · v + 0x2092F00) * p + cy      ; row1 = 0x2092EF4..EFC, cy = [0x2A9870C]
depth    =  row2 · v + 0x2092F10                ; row2 = 0x2092F04..F0C
```

The camera matrix at `0x2092EE4` is built at `0x67C920`. At `0x67CBE8` it **multiplies row 0 by `[0x2A98708]` (xscale) and row 1 by `[0x2A98710]` (yscale)**. The screen width is passed to the camera setup as the perspective numerator (copy at `0x3575F48`).

**Where xscale and yscale come from: `0x4DC540`**

```
cx     = W/2                                   (0x4DC571; W/2 - W/12 in one mode)
A      = (1/3) / (W * 0.25)          = 4/(3W)  (constants 0x3686688, 0x3686690)
xscale = 0.8 * zoom                            (0x4DC5CD: fld [0x36866A8]=0.8; fmul [0x6B83FC])
yscale = H * A * 0.8 * zoomY * -1.0  = -0.8 * 4H/(3W)
cy     = H/2 - H/16
```

Because the numerator is W, the horizontal pixel scale is proportional to W, while the vertical one is proportional to W × 4H/3W = 4H/3. On a 4:3 screen the two match. On anything wider, horizontal FOV and vertical FOV are both fixed, so the picture is stretched horizontally.

**Fix (0.1.0):** at `0x4DC5CD`, replace the 12 bytes

```
D9 05 A8 66 68 03     fld  dword [0x036866A8]   ; 0.8
D8 0D FC 83 6B 00     fmul dword [0x006B83FC]   ; zoom
```

with `call ws_xscale` + 7×`nop`. `ws_xscale` computes `H * (0.8*4/3) / W * zoom` (`fild [0x3673708]; fmul [k]; fidiv [0x367370C]; fmul [0x6B83FC]`), which leaves one value on the FPU stack, exactly like the original. Result: xscale = yscale magnitude, square pixels, constant vertical FOV, and a horizontal FOV that grows with the aspect ratio (Hor+).

**Other readers of xscale and yscale:** only the matrix builder (`0x67CBEE…`) and `0x5842A4`, which is an inverse projection (screen to world, used for mouse picking). Both stay consistent with the patch.

**Play test (16:9, 3840×2160):** world proportions are correct. No pop-in at the screen edges was observed; the game's fog of war also hides distant objects. Mouse picking feels unchanged. Cutscenes still play pillarboxed at 4:3.

**Open questions**

- Culling: no problems seen yet, but it hasn't been confirmed in code. Watch for objects popping in at the left and right edges, especially on 21:9.
- `0x4DC640`: when the flag at `0x357DBA4` is set, both scales are multiplied by 0.9375. The mode this belongs to is unknown; it's consistent with the patch either way.

## 2026-11-20: Frame rate and audio notes

- **Frame rate:** the game reportedly runs too fast above 60 FPS (community reports, not yet checked in code). DDrawCompat is a requirement and has its own limiter (`FpsLimiter`), so capping is left to it and isn't done in this mod. During logging, DDrawCompat's log showed `FpsLimiter = off` and `VSync = app`, yet the game ran at about 63 FPS (314 frames per 5 s). Something may already be limiting it, possibly the game itself or GOG's `FrameLength` option. Still open.
- **EAX:** the install ships EAX 2.0 region data (`data\eax*.dat`). `SoulbringeVC.exe` imports `EAX.DLL` (Creative, not shipped) and DirectDraw directly, without `patch.dll`. `SoulbringeVCnoeax.exe` still queries `IKsPropertySet` (`0x6B6358`) on its sound buffers and sets EAX 2.0 listener and buffer properties (property-set IDs at `0x36AA4A4`/`0x36AA4B4`, setters around `0x698030`). With a DirectSound that supports EAX (DSOAL), this path may switch on without any patching. Scheduled last; see ROADMAP 0.5.

## 2026-11-21: Renderer reload bug, UI frame captures

**Bug in 0.1.0 (fixed in 0.1.1):** the renderer DLL is loaded, freed and loaded again (launcher-style `Detect`, then real use, in the same process). The widescreen patch from the first instance stayed in the exe and called into freed memory. It worked by luck because the DLL was reloaded at the same base. Fix: restore the original bytes on `DLL_PROCESS_DETACH` when `lpReserved == NULL` (FreeLibrary), and accept our own `E8 rel32 + 7×NOP` signature when patching.

**F9 frame captures (3840×2160)**, all coordinates on the 640×480 canvas:

| Screen | Content |
|---|---|
| Main menu | 6 background tiles (`0x004B686A`, 213.33×240 each, materials `0x66`–`0x6B`); the buttons are baked into the background. Text plus cursor only. |
| Options | Same 6 tiles plus sprites via `0x004A9195` (sliders, frames). |
| Gameplay | 3D world (depth > 0), **right column** = `0x004B686A` material `0x49` (x 536.67–640, y 0–420, 2 tiles) plus material `0x4B` (weapon box); **bottom bar** = `0x004B686A` material `0x4A` (x 0–640, y 420–480, 3 tiles), `0x4D` (health/mana bars, y 431–471), `0x004A9195` material `0x4A` (bar ornaments y 406–420), material `0x59` (left bulb). Column labels and action slots are text. |
| Inventory / character / other menus | The same 6 full-screen tiles (texture handles reused per screen) plus sprites. The bottom bar is part of the background art, with its bulbs and bars drawn on top. |
| Conversation | HUD hidden; full-screen overlay (`0x004B686A` material `0x4D`, 0–640×0–480), portrait panel `0x004A9195` material `0x6E` (x 470–614, y 19–163), wrapped text. |

**Mouse cursor:** `0x004A9195` material `0x52`, a 32×32 px sprite drawn 1:1 (not scaled with resolution).

**UI 3D models** (inventory items, weapon icon in the right column): drawn by `0x0048EA4B` with **z = 0 and rhw ≈ 0.333**, laid out stretched like the 2D UI. The world always has z > 0. So depth 0 identifies them as UI.

**Text:** `0x0042B0BC` sits inside `0x42B020`, which flushes a batch of up to 10 already laid-out glyphs per font material (`0x4E`, `0x4F`, `0x50`, `0x51`). Glyphs are drawn at 1:1 font pixels (6–14 px tall at 2160p), so text gets smaller as resolution rises. Line spacing is 20 px, and wrapping is done at the current pixel width. Scaling afterwards would overflow panels, so the font scale has to go into the string layout code (to find; it fills the glyph records at `[batch+0x14…]` that `0x42B020` reads).

**Renderer:** `CommitTri` only adds to the vertex count of the bucket; vertices are read at `RenderAllBuffers` or `EndFrame`. The proxy can therefore adjust UI vertices in place at any point before those calls.

## 2026-11-21: UI layout step 1, and automated test data

**Layout (0.2.0-dev):** UI vertices are re-placed in the proxy at `RenderAllBuffers`/`EndFrame`/`EndScene`, using the rules in `src/ui_layout.inc`. Full-screen menus (detected by the 6-tile background) are pillarboxed. In gameplay, the right column (canvas x ≥ 536.67, y < 420) is anchored to the right edge, and the bottom bar (canvas y ≥ 405) is placed bottom-center, both only while their tiles are on screen. Sprites, glyphs and the cursor are moved without changing their shape ("rigid"); canvas-sized art is mapped per vertex ("stretched"). UI 3D models arrive one triangle per `AddTri`: touching triangles with the same material are grouped and moved together.

**First in-game test failed, and why:** the UI was classified as world because the check was "depth == 0". UI depth is tiny but not 0; the log's 3 decimals hid it. **World vs UI is now decided by rhw:** world < 0.002, UI models ≈ 0.33, flat UI ≈ 1.0. The replay test now uses realistic values to catch this kind of mistake.

**Automated logging (Log=1):**
- One log per session: `SoulbringerModern_<exe>_<pid>.log`, with date and time.
- **Screen fingerprint** per frame: hash of the set of (caller, material) pairs of UI drawn, plus the menu flag. When it changes and stays the same for 8 frames, `event: screen XXXXXXXX stable` is logged and, the first time a fingerprint is seen, the next frame is captured automatically (`AutoCapture=1`).
- Captures now include the **layout decision** per buffer (`M` menu, `B` bottom bar, `R` right column, `-` untouched; `S` stretched, `G` rigid, `C` cursor, `D` 3D model) and the bounds after layout.
- `event: click L/R` with OS cursor position, the game's cursor (sprite position before layout) and where it was drawn. Groundwork for HUD click mapping.
- `event: mode menu -> game` transitions.
- Statistics windows every 30 s instead of 5 s.

**Tests:** `tests/replay/replay.py` replays every recorded capture through `src/ui_layout.inc` (built natively) and checks the placement rules. `tools/sbm_log.py` summarises a session log and draws before/after pictures.

## 2026-11-21: Gameplay detected as menu (fixed)

**Play test:** menus, inventory, character and journal were pillarboxed correctly, but in gameplay the HUD sat in the centered 4:3 position, and the cursor stopped at the 4:3 edges.

**Cause, from the automatic session log:** `game frames 0`; every frame was decided "menu". Gameplay frames draw and flush the HUD *before* the world, so at the first flush there was no world evidence yet, and the decision fell back to the previous frame's mode. After the main menu that was "menu", and it then repeated forever. The single-frame replay test could not see this, because the state comes from the previous frame.

**Fix:** menu = "the full-screen menu background was drawn in this frame". Menus always draw it first (before the first flush), and gameplay never draws it. No carry-over from the previous frame, so there is no one-frame lag either. Also: the gameplay cursor is never anchored to a HUD part, so it always follows the real mouse (it was being pulled along when over the bottom bar or the column).

**Test change:** `tests/replay/replay.py` now replays each session's captures in order through one harness run, so state that carries over between frames is tested. New checks: the gameplay cursor must not move. The old code fails the new session test exactly as seen in game; the fixed code passes all 24 recorded screens.

## 2026-11-21: Split HUD confirmed in game; tooltips; HUD hover offset measured

**Play test:** the in-game HUD is split correctly (bottom bar centered, column at the right edge), and menus and gameplay are detected correctly (`event: mode` lines follow every screen change).

**Tooltips:** `0x00456ABD` draws the small hover/tooltip box next to the cursor (about +17 px right of the cursor). Over the HUD, the layout rules pulled it (and its text) up to about 100 px away from the cursor. Fix: in gameplay, `0x00456ABD` boxes and glyphs inside them are never anchored, so they stay with the cursor. A replay check enforces this.

**HUD hover/click offset (step 3, open):** the game still hit-tests its HUD buttons at their original stretched positions. Offset between a drawn button and where the game expects it, at 3840×2160:
- bottom bar: `480 − 0.25·x` px (+480 at the left end, about +300 at the inventory button, 0 at the center, −480 at the right end)
- right column: `0.25·(3840 − x)` px (+155 at its left edge, 0 at the screen edge)

The game's cursor is not the OS cursor (`event: click` shows them differing), so the fix has to give the game's HUD hit-testing an inverse-mapped cursor position while the world keeps the real one.

## 2026-11-21: HudLayout setting

`[UI] HudLayout = split | right | center | stretched` (read with `GetPrivateProfileStringA`, first letters). In `ui_how()`, the right column and the bottom bar each get an anchor per layout: split = column right, bar center; right = both right (the whole 4:3 HUD sits flush in the bottom-right corner); center = both center; stretched = untouched. The tests replay every recorded session under all four layouts and check where the column and bar tiles land.

Fix order agreed: 1. layout (done), 2. HUD hover/click mapping (uses the active layout's inverse mapping), 3. text scaling, 4. conversation screen.

## 2026-11-21: MaxAspect (aspect-ratio cap)

`[Display] MaxAspect` (0 = none; `16:9`, `21:9`, `64/27`, `2.39`…; values below 4:3 count as 4:3). It is a safety net for ultrawide screens, which can't be tested here (the test screen is 16:9). It can be tested on 16:9 by setting the cap below it, e.g. `16:10` or `4:3`.

- **World:** the Hor+ projection already gives square pixels with a scale that doesn't depend on width (`x_pix ∝ 0.8·4H/3`), so a capped screen shows the same image as a narrower screen; only the visible width differs. The parts beyond the cap are covered by **two black rectangles**, drawn every gameplay frame through the original `AddTri`/`CommitTri`. To look like an ordinary call, they copy the bucket, material and fourth argument of the right-column HUD tile the game drew (bucket 0, the same pass as the HUD, over the world), with black vertex colour (texture × diffuse = black) and a UV inside the tile. The remembered material is dropped on `DestroyAllTextures`.
- **HUD:** `map_right` anchors to the capped right edge; `center` is unchanged (it's the screen centre either way); `HudLayout=stretched` (or `Layout=0`) is stretched over the capped area instead of the full screen.
- **Menus:** unchanged (4:3 pillarbox already fits any cap ≥ 4:3); with `Layout=0` they are stretched over the capped area.
- **Tests:** every session is also replayed with caps 16:10 and 4:3 (split, right) and 16:10 with `Layout=0`. Checks: bars exactly cover 0..left and right..W in gameplay, no bars without a cap, HUD tiles on the capped edges.

## 2026-11-21: Hover and text logging; tooltip layout fixes

**Goal:** know where the cursor is relative to what the game shows for it (labels over world objects, HUD and menu tooltips), as groundwork for scaling text and the translucent boxes around it.

**String function:** `0x42B020` (glyph flush) has no direct callers (it's reached through a runtime pointer). Instead of static tracing, the debug log now **walks the game's stack at every text draw**: it records return addresses into the exe that follow a call instruction (the call chain of the string code) and pointers to printable strings (the words being drawn). Each distinct string and chain is logged once: `text: "<words>" font m=.. first glyph at (x,y) h .. via A < B < C`.

**Hover events** (`src/hover_log.inc`, Log=1): every frame the cursor sprite (game coordinates), the `0x00456ABD` boxes and the glyphs inside them are noted from the game's own vertices, plus the three smallest world draw calls under the cursor. When a box appears, changes or disappears, the log writes: words, cursor (screen and canvas), region (world / hud-bar / hud-column / menu), box size and offset from the cursor, glyph count, lines, text size, glyph height and margins.

**First numbers (from recorded frames, 3840×2160):**
- world object labels: box offset **(+11,+30)** or **(+11,−10)** from the cursor
- HUD/menu tooltips: **(−17,−38)** over the bottom bar and menus, **(−17,+2)** over the column
- every box is **46 px** tall; margins about **19 px** left/right and **17 px** top/bottom; glyphs **9–12 px**, one line. All fixed pixel sizes that don't scale with resolution, so box and text have to be scaled together.

**Layout fixes found with this data:**
- In menus, a tooltip box was squeezed to 4:3 proportions and its text moved separately, so the text could drift out of the box. Now each tooltip and its text move as one rigid piece, by the offset of the box's left edge (≈ the cursor's own offset). In gameplay the offset is 0 (the cursor is not moved).
- A tooltip box and its text can be drawn in different flushes, in either order. The tooltip list is now kept for the whole frame, and the previous frame's tooltips are used as a fallback.

**Tests:** the replay feeds every captured screen twice and checks the second frame (screens are steady in game and some state carries over). New checks: tooltip boxes keep their shape, and text keeps its position relative to its box. The harness can also run the debug-log code (`G 1`), so hover events can be generated offline from recorded frames. `tools/sbm_log.py` prints a hover timeline, the sizes seen (box heights, offsets, glyph heights, margins) and the text catalogue.

## 2026-11-21: First hover session analysed; UTF-16 text logging

**Session 20460** (3840×2160, split HUD): 992 hover events, 600 text entries, 32 screens, **0 clicks**.

| Where the cursor is | Box offset from cursor (px) | Box |
|---|---|---|
| world object label | (+11, −10) or (+11, +30) | 46 px tall, one line |
| HUD bottom bar | (−17, −38) | 46 px |
| menu | (−17, +2) or (−17, −38) | 46 px |
| multi-line panels (not cursor tooltips) | fixed place | 48 / 88 / 108 / 128 px, 20 px per line |

Margins are 19 px left/right and 17 px top/bottom; glyphs 9–11 px. Every size is a fixed pixel count, the same at any resolution: at 4K the text is a quarter of the height it has at 640×480. Text scaling must scale the font, the line spacing, the margins and the cursor offsets together, around the cursor anchor, so the box stays next to the cursor and the object it names.

**Words:** the stack walk found real strings only for ASCII ones (loading screen, level names, `lang\english\e_panel.uni`). The game's text is **UTF-16**, so the walk now also tests every stack value as a UTF-16 string and as a pointer to an object whose first field is one (the layout code at `0x4345A4` reads `[[ecx]+i*2]`). UTF-16 hits are logged with a `~` prefix, e.g. `text: "~Inventory" ...`.

**Call chain found:** `0x635462` calls `0x42B024` (the real glyph-flush entry) once per text object, walking a list from `[[0x1E4CFBC]+4]+8` linked through `+0x510`; `0x432300` calls `0x4345A4`, which lays out one UTF-16 string. These are the candidates for hooking text size directly (step 3).

**Tests:** this session is in `tests/data/session-2026-11-21-1450.log` (hover/text lines stripped); all 8 configurations pass.

## 2026-11-21: Clicks in gameplay come from DirectInput

The click log used `GetAsyncKeyState`. Every click recorded so far was in a menu; a whole session of clicking on objects in the world logged none. In gameplay the game reads the mouse through **DirectInput** (`DirectInputCreateA`, version 0x700, object at `[0x3673628]`), which bypasses the Windows button state.

The game keeps two device wrappers at `[0x367361C]` and `[0x3673620]`, with the DirectInput device at wrapper+8. With `Log=1`, the DLL now finds the one whose `GetCapabilities` reports a mouse and watches its `GetDeviceState` (+0x24) and `GetDeviceData` (+0x28) results for the button bits (state offset 12..15 / `DIMOFS_BUTTON0..3`). Presses between frames are latched so short clicks aren't missed (`src/dinput_mouse.inc`).

**Crash fix (same day):** the first version gave the device object a copied vtable and matched DIDEVTYPE 3, which is the *keyboard* (mouse = 2); the log showed "128 buttons". The game crashed right after the intro. DirectInput validates each object's vtable pointer on calls, so a foreign vtable makes the keyboard reads fail, and the copy also pointed into this DLL, which the game unloads and reloads. Now the object is left alone: the two entries are patched **in the device's own vtable** (VirtualProtect), the wrappers pass every call through and only read the results when the device is the mouse, and the entries are restored on every unload. The type and button count of both devices are logged. (GOG's `patch.dll` also wraps DirectInput, so the vtable may be its; that doesn't change the approach.)

The click event now says where the press came from (`os`, `di` or both), the game cursor in screen and canvas units, the region (world / hud-bar / hud-column / menu), the label that was showing, and the world draws under the cursor (format example, numbers made up):

```
event: click L (di)  cursor (1904,1012) [canvas 317.3,224.9] world  os (..)  screen 1D5EAE24 game frame 5120
        on label "~Chest"  box (1915,1042)..(2003,1088)
        under cursor: world 0048EA4B m=1A3  (1870,960)..(1950,1060)
```

## 2026-11-21: Inverse HUD mapping, click diagnostics, click tests

**First click session** (15:17, pid 2500, split): the DirectInput hook found the mouse (type 2, 5 buttons); 19 clicks, all `di`: 4 on the bottom bar, 7 in the world, 8 in menus, none on the column. The OS cursor does not follow the game cursor in gameplay (it stayed at one spot during the bar clicks), so the mapping has to use the game's cursor.

**`ui_hud_aim()`** (`ui_layout.inc`): for a screen point, which HUD part the layout drew there (bar, column, or world) and the x where the game has that point. It is the exact inverse of the drawing: it asks `ui_how()` for each part's mapping, so it follows `HudLayout`, `Layout` and `MaxAspect`. Column is tested first (canvas y < 420), as in `ui_how()`. Rigid sprites move by their centre, so inside one the result can be off by a few px; art tiles map exactly. `ui_geom()` now holds the per-frame geometry (shared with `ui_flush`).

Replaying the four bar clicks (split, 3840×2160):

| Frame | Clicked at x | Game has that point at x | Miss | Result in game |
|---|---|---|---|---|
| 809 | 1968 | 1984 | −16 | menu opened |
| 951 | 2845 | 3153 | −308 | nothing |
| 1020 | 3233 | 3671 | −438 | a menu opened (likely a different button) |
| 1666 | 1886 | 1875 | +11 | menu opened |

**Debug log:** each gameplay click gets an `aim:` line (drawn part, game point, game hit-test, miss), and `event: click result` 20 frames later (or at the next click) with mode and fingerprint before/after.

**Tests:** round trip for all configurations at 16:9, 21:9 and 16:10; the in-game measured offsets; recorded clicks replayed (session `tests/data/session-2026-11-21-1517.log` added) and compared with the DLL's `aim:` lines when present. Optional `tests/data/hud_buttons.txt` names the buttons; mismatches become failures once `STEP2_DONE` is set. The first grid put bar points at canvas y = 421, which `ui_how()` counts as column (an element at y ≤ 421 with x ≥ 536); the only real element there (`0x004A9195` m=4A at x 561, y 406–420) lies inside the column, so the rule is right and the grid uses y = 422.

**Second click session** (16:00, pid 26384, split): 25 gameplay clicks, 24 on or near the HUD (9 on the column); all 25 `aim:` lines agree with the harness. Misses grow toward the edges as predicted: bar centre +1/+9 px (menus open), bar left +403…+417 px (always the same menu, `F0CB4983`: a neighbouring button), bar right −300 px (nothing), column +30…+128 px. Clicks on the ends of the bar's old stretched area (x 327, 3730) are drawn as world but still hit-tested as HUD by the game. The hover-label words are still stack junk (system strings, environment variables); the filter has to be tightened.

## 2026-11-21: Debug screenshot key

`[Debug] ScreenshotKey` (default F11, Log=1 only, `src/screenshot.inc`). A press requests a frame capture (a new marker); when that capture has been written (EndScene), the next StartScene grabs the window, because the captured frame is then on screen. If no capture finishes within 120 frames the grab happens anyway. Saved as 24-bit BMP to `<game folder>\Screenshots\SBM_<pid>_<n>.bmp`; the log line `event: screenshot <n> (capture <marker>) saved ...` pairs it with `FRAME CAPTURE <marker>`. GDI (`BitBlt` etc.) and the extra user32/kernel32 calls are resolved with `GetProcAddress` at the first press, so the import table stays kernel32 + user32. The grab is tried from the screen DC at the client area first (what DWM shows), then from the window DC; an all-black result (32×32 sample) is logged as a warning, since fullscreen flip modes can hide the picture from GDI. Untested in game yet.

## 2026-11-21: Screenshots work; HUD button map

**Screenshot key confirmed:** session 10964 saved 19 F11 shots, all `from screen`, none black (DDrawCompat fullscreen is visible to GDI here). Each paired with its frame capture.

**Button map** (`tests/data/hud_buttons.txt`, 34 buttons, canvas units): bar orbs and frames measured from screenshot 1 and mapped back to canvas, HP/mana fill exact from capture 6, names from the tooltips visible in the shots: Compass, Inventory screen, Hit Points, Mana Points, Options screen, Enemy, (enemy) Hit Points, Character screen. The right big orb is a feature that unlocks later in the game (per the user); it has no tooltip or action yet, so it stays in the map as `right-orb` and is checked once unlocked. Column: weapon `<`/weapon/`>`, six icons (potion, spell, ranged, melee, food, help), move slots (CUT, CUT LOW, 3 more), COMBO, 10 slots. The orbs are part of the bar tile art (only the compass has its own sprite, `0x004A9195` m=59), so no per-button draw calls exist to detect them.

**The map explains every recorded result:** drawn compass -> game hits Inventory (the menu that opened, `F0CB4983`); drawn character portrait -> Enemy (nothing happens); drawn right orb -> Character screen; drawn potion -> spell, melee -> food. Clicks on the old stretched compass area (now world) still hit Compass.

**Prediction per layout** (button centre clicked, no fix): split 27/34 work, right 25/34, center 5/34 (the whole column misses). With the inverse mapping every button maps back to itself in every configuration (new test).

**Harness:** limits raised (2M vertices, 200k buffers) for the 40-screen session. The logged hover-label words are still junk, while the screenshots show the real tooltip text: tightening the string filter remains open.

## 2026-11-21: Where the cursor lives; HUD mouse fix (step 2)

**Cursor** (static analysis of `SoulbringeVCnoeax.exe`): the game cursor is a block at **`0x3559114`**: `int x, y` (screen px), `z`, `buttons[4]` at `0x3559120`. Every screen loop (`0x424DDC`, `0x42600A`, … and the gameplay routine **`0x6307F0`**) updates it the same way: if `[0x213CB3C]` (DirectInput in use), `0x69DBD0` calls `0x69DEF4`, which calls the mouse device's `GetDeviceState(16, 0x3559114)` (vtable `+0x24`) **straight into the cursor block**, then adds the movement to the previous x, y and clamps to the screen; otherwise `0x69DB20` fills it from `GetCursorPos` minus the window origin (`[0x36736C0]`, `[0x36736C4]`). Movement is kept at `0x3575F34`/`0x3575F38`. With the right button held and `[0x6B840C]` set, the game calls `SetCursorPos(old)` and puts its cursor back (camera drag), which is why the OS cursor in the logs stays put. Helpers: `0x52F690`/`0x52F6B0` return cursor x/W, y/H (entries in the table at `0x6B8A50`).

**HUD hit-testing** is not in one place: the cursor is read in 559 places (most in per-screen copies of the same loop). The coarse "is the cursor over the HUD" test is **`0x5171E8`** (eax = x, edx = y): x > 5/6·W (when `[0x2A98754]` is 0, column shown) or y > 7/8·H; world handlers call it to ignore clicks on the HUD. Other cursor-rect tests seen: `0x62A840` (a 768×512 layout via `0x4226A4`/`0x4226C4`), `0x4B0A40` (an overlay at x 0..256).

**Fix (`HudMouse`, default on):** instead of patching the hit tests, change the cursor at the source. The existing DirectInput vtable patch (`dinput_mouse.inc`, now active whenever the layout is on, not only with `Log=1`) sees the game's `GetDeviceState` into `0x3559114`: it notes the old x, y, lets the call run, and `ui_hud_mouse()` keeps the **real** mouse position from the raw movement. If the real position is over a drawn HUD part, `ui_hud_aim()` gives the game's point for it; the movement is rewritten so the game's own "old + movement" lands exactly there (otherwise on the real point). Only in gameplay; menus pass through (they draw the cursor where the game has it). Right-drag with `[0x6B840C]`: movement passed through, real position kept. If the game moves its cursor itself, the real position resyncs. `ui_flush` then draws the gameplay cursor sprite and the tooltip next to it shifted by real − game (`g_hmDX`); over the world the shift is 0.

**Tests:** the harness simulates the game's mouse update (`Q`/`C`/`D` commands). For every configuration at 16:9, 21:9 and 16:10: each of the 34 buttons, reached by moving the real mouse onto its drawn centre, puts the game's cursor on that button; sweeps across the bar and the column out and back end exactly where expected (no drift, no sticking where the game clamps); menus and right-drag pass through; the cursor sprite is drawn at the real mouse. With the fix switched off in the harness, these fail as in game (compass -> inventory). Clicks recorded with the fix carry a `hud mouse: real (x,y), game cursor (x,y)` line and are checked strictly against `hud_buttons.txt`.

**Known limit:** where the stretched HUD used to be but the world is drawn now (beside the centered bar, the strip just left of the column), the game still treats the cursor as over the HUD. Next: in-game check with `split`, then `right`.

## 2026-11-21: HUD mouse confirmed in game (split); ghost tooltips fixed

**Play test, split** (session 16:57, pid 9920): 137 gameplay clicks, 54 on the HUD, every one on the button drawn under the mouse (compass, inventory, options, character, weapon `<`/`>`, all six icons, move slots, combo, the right orb). Cursor placement good.

**Ghost tooltip** (session 17:05, pid 13064, screenshot SBM_13064_001): hovering the empty world left of the bar showed "Compass". Real (347,2005) is world, so the game got the real point, which is inside the stretched compass. **Fix (`ui_hud_dead`):** for a real point over the world, the game gets the nearest point outside its own HUD area: canvas y 404 with the bar (above its ornaments at 405), canvas x < 533 above y 420 with the column (the game's coarse test is x > 5/6 W). Points the game never had as HUD are unchanged. The cursor sprite and its tooltip are now shifted in y too (`g_hmDY`). Trade-off: a world click in those strips acts on the nearest point above / left of the line; in the corner under the column that can be a few hundred px away.

Also: when the game moves its cursor itself, the real position now simply resyncs to it (an attempt to keep the last offset broke the tests).

**Tests:** whole-screen check, 14,400 points per configuration (24 configurations): over a drawn HUD part the game is on the same button; over the world the game is outside its HUD and on no button, and unchanged where the game never had HUD. Cursor sprite drawn at the real x and y in the strip. Recorded clicks with a real position are replayed through the current `ui_hud_mouse()` (not the logged game cursor of that day's build); sessions 16:57 and 17:05 added. With `ui_hud_dead` disabled the test fails at canvas y 405 as in game.

## 2026-11-21: Can the world strips get the real cursor? (investigation)

**Question:** the dead zone (`ui_hud_dead`) moves world clicks in the strips where the stretched HUD used to be. Could the HUD and the world see different cursors instead?

- `0x52F690`/`0x52F6B0` (cursor x/W, y/H) sit in the engine interface table at `0x6B8A50`, which the game hands to `data\ai.dll` through its only export `exchangeinterfaces` (game side `0x44D5DC`, passing `&[0x35767C8]`; ai.dll keeps it at `0x10085ACC`). ai.dll calls ~60 entries of the table but **not** `+0x30`/`+0x34`, and the exe never calls them directly: no separate cursor channel for the HUD. HUD and world code both read `0x3559114` in the exe.
- World interaction goes through **9 functions** that call the coarse over-HUD test `0x5171E8` and/or the world pick `0x509094`: `0x508C68`, `0x540C34`, `0x554E30`, `0x555140`, `0x557384`, `0x558DA8`, `0x58A820`, `0x58DE90`, `0x58DEF0`.

**Possible proper fix (not done):** keep giving the game the HUD-safe (dead-zone) cursor by default; hook those 9 functions so they see the real mouse while they run (entry/exit code patches with verified bytes and restore on unload); replace `0x5171E8` with a test on the drawn layout. Unknowns: hover labels over world objects may be computed elsewhere and would still use the dead-zone point. Cost: ~10 code hooks, each a crash risk until tested in game. Decision pending with the user.

## 2026-11-21: Tooltip and label scaling (TextScale, step 3 part 1)

**What is scaled:** one-line tooltips and labels at the cursor: a `0x00456ABD` box 40–52 px tall whose top-left is within the game's cursor offsets of the cursor tip ((-17,-38) bar/menus, (-17,+2) column, (+11,+30)/(+11,-10) world labels; accepted: dx -30..30, dy -50..40). Box and glyphs (text inside the box, matched as before) are transformed together: `p' = anchor + offset + (p - anchor) * TextScale + shift`, anchor = cursor tip (top-left of the 32×32 cursor sprite, game coordinates), offset = HUD mouse offset in gameplay or the cursor's own menu mapping, shift = moves the scaled box back on screen. Glyph size, spacing, margins and the gap to the cursor all grow by the same factor, so the tooltip keeps the game's placement relative to the cursor. Fixed boxes (multi-line panels, the two small corner boxes) are not touched; their text wraps in the game's layout code (later).

**Frame order:** the cursor sprite is often drawn in a later flush than its tooltip, and the text in an earlier one, so the anchor is the last cursor seen and tooltips carry over from the previous frame (as before). A box now updates an entry copied from the previous frame instead of adding a second one (that made the box find a stale, unscaled entry). In game a new tooltip's text can be unscaled for its first frame.

**Tests:** replay at TextScale 250 (split, right), 300 (split capped 16:10) and 250 (stretched, Layout=0, capped); each screen fed three times, third checked. Checks: cursor tooltip boxes scaled exactly, on screen, at the scaled cursor offset (gameplay); glyphs scaled and kept in place in their box; other boxes unchanged. 67 cursor tooltips and 23 other boxes in the recorded data; with scaling disabled 300 checks fail. Not checked offline: how upscaled glyphs look (texture filtering).

**Fix, same day (session 21:12, screenshot SBM_26696_001):** hovering the column's COMBO slot showed the slot's own "COMBO" label magnified under the "Combo screen" tooltip: any text inside the box was taken as tooltip text. Measured over all recorded cursor tooltips: their one line of text has glyph centres 21–25 px below the box top (610 of 614 glyphs); other text under a box sat at 9–10 px (slot labels) and 49 px (a menu label below the box). Cursor tooltips now only take glyphs centred 14–32 px below the box top (`tip_has`, tip field 11). New check: text under a scaled tooltip keeps its size; without the band it fails on the COMBO label and on the menu label (session 13:40, capture 13).

**Bug report, 21:25:** "hovering over anything with text still magnifies that word when the tooltip appears" (after the band fix). Session 21:24 (pid 23876): 4 cursor tooltips captured (1 gameplay, 3 menus); in each, the text in the box's middle line is only the tooltip's own objects (1–3 text objects drawn right after the box), as in all older data (76 tooltips). So no foreign text is scaled any more; the likely cause is the look itself: the game's 9–11 px bitmap glyphs stretched 2× beside unscaled text read as a magnifier. Not confirmed (no screenshot). Logged as a ROADMAP bug; expected to be solved by laying text out at the larger size (step 3 proper) instead of stretching the drawn quads.

## 2026-11-21: Game-wide text (step 3), first findings

**Fonts (`data\*.fnt`, 110,664 bytes each; `numg`/`numr` 770):** `u16 count`, then one 32-byte record per character: `u16 code`, `u16` (junk, 0xBFF7), `i32 texture` (font material: 0x4E, 0x4F, 0x50 … as in the logs; 0 = none, e.g. space), `i32 u`, `i32 v`, `i32 width`, `i32 height`, `i32` (0), `u16` (vertical offset? 0 for space, 4 for most), `u16 0x65`. Example `16xB` 'ß': material 0x4E, u 0, v 39, 13×9 px, offset 4. 5PxB has 202 characters (space = width 4, no texture). The exe names: `5pxb/5pxr/5pxx/5pxy`, `16xb/16xx/16xy`, `phil`, `hbut`, `magc`, `mgrn`, `mred`, `cred`, `numg`, `numr`, `debug.fnt`.

**Consequence:** width and height are both the glyph's size on screen and its rectangle in the font texture. Scaling the font data would make the game read the wrong part of the texture: the scale has to be applied in the layout code (screen sizes, advances, line heights × scale; texture rectangles unchanged).

**Glyph flush `0x42B024`** (ecx = text object; `+4` glyph count, `+8` material): asks the renderer for vertex space (`[0x35767D4]+0xBC`, the `0x0042B0BC` caller in the logs) and copies per-glyph records whose corner positions are already in screen pixels (`+0x14/+0x18`, `+0x2C/+0x30`, `+0x44/+0x48`, …) with integer texture coordinates (`+0x20/+0x24`, `+0x38/+0x3C`, …, × 1/texture size from `0x3678458`…). It only adds global offsets (`0x3678450`…). So all sizes are decided in layout.

**Layout `0x4345A4`** (thiscall, arg = start index in a UTF-16 string at `[ecx]`): looks each character up by binary search in a table of 6-byte entries (`u16 code, u16 …`) at `[[ecx+0x204]]` (two modes by `[ecx+0x1C4]`), then measures: reads widths through the font object (`[edi+0xC]`, `[edi+0x14]`, `[... + 0x10]`), with what look like kerning pairs (`[esi + 8*eax + 4]`). It seems to measure words (for wrapping); where the glyph records are emitted is not found yet.

**Plan:** (1) find the in-memory font object and the function that emits glyph records (positions + UV) and the line height; (2) scale screen positions/advances/line height there by `TextScale`, leaving UVs; (3) scale the word measurement used for wrapping the same way, so the game wraps at the larger size; (4) box margins and cursor offsets; (5) replace the proxy-side tooltip stretching. Tests: new captures replayed as now, plus checks that glyphs keep their texture rectangles while growing.

## 2026-11-21: Text decoding (step 3, phase 1)

**Where glyphs come from:** batches are built by `0x626480` (add glyph; called only from the draw-string code `0x433B80`–`0x4341AB`): it picks or creates the batch list for the glyph's font material and calls `0x626720` → `0x626960` (append, max 10 per batch, `ret 0x1C`) → `0x626AE4` (copies 96 bytes of corners and texel ints into the record, plus colour and the pen position as doubles at `+0x64…+0x78`). New batches are 0x518 bytes (`0x6269E0` initialises them). The draw-string code reads the font record at `+8` (u), `+0xC` (v), `+0x10`, `+0x14` and spans u by `+0x14`, v by `+0x10` (`0x433A76`).

**Batch layout** (seen at the glyph flush `0x42B024`, ecx = edi = batch): `+4` glyph count, `+8` font material, glyph k at `batch + k*0x80` with corners `+0x14/+0x18`, `+0x2C/+0x30`, `+0x44/+0x48` (floats) and texels `+0x20/+0x24`, `+0x38/+0x3C`, `+0x50/+0x54` (ints), colour `+0x78`; next batch `+0x510`.

**Decoding (`src/text_decode.inc`, Log=1 only):** the hook stub saves the game's registers, so at the text AddTri (`0x0042B0BC`) the batch is `frame[-9]` (edi). The 16 fonts are read once from `data\*.fnt`; each glyph's texel rectangle (both pairings of the two size fields) is looked up in a hash of all 2,700 distinct font rectangles, none of which is shared by two characters. The characters travel with the pending draw (`Pending.td`) to: frame captures (new line `chars "..." font X` before `glyphs:`), hover events (label = the text inside the box, line by line), and the text catalogue (`text: "<line>" font X at (x,y) size w x h`, each new line once). Lines are joined across batches by position (level within 0.6 line height, gap ≤ 2.5 heights), a gap over 0.35 height (≥ 3 px) is a space. The stack walk (which mostly found unrelated strings, even the PATH) is gone. Unknown glyphs (e.g. clipped at a panel edge) show as `?`; the first 12 are logged with their texels.

**Tests:** with `SBM_FONT_DIR` or `SBM_GAME_DIR` set, every glyph of every font is stored as the draw code stores it and must decode back (2,700 glyphs); "Combo screen" drawn as two interleaved batches (16xB: C b s c e in 0x4F, o m r n in 0x50) must come out as one catalogue line. Without the fonts these checks are skipped. `tools/sbm_log.py` reads the `chars` line. New import: `ReadFile`.

**First session with decoding** (21:45, pid 9744, 18 screenshots): 235 catalogue lines; real words throughout ("Load Game", "Food and drink", "Potions and scrolls", "Place in Backpack", "Armour Value", NPC names in `mgrn`, save dates in `magc`, HUD tooltips in `hbut`, Options/character labels in `16xY`). Fixes from it:
- **Inventory item tooltips were never scaled** (user report: "Apple" tooltip tiny). They are placed differently: centred on the cursor (centre about +2 px) and 88 px below it, e.g. "Apple" box at (−33, +88), "Map of Madrigal" at (−65, +88). The cursor-tooltip rule now also accepts one-line boxes centred on the cursor (−8..+12 px) 70–110 px below it (DLL and test mirror). Session added as `session-2026-11-21-2145.log`; without the rule the replay fails on capture 31 ("tooltip box 71x46 -> 71x46, expected x2.5").
- **Clipped glyphs** (last letter of every Options/character label, the "O" of the COMBO slot label: one texel narrower) decoded as `?`. Top-left corners are unique too once the material is included (2,700 keys, 0 clashes), so a glyph not found by its full rectangle is matched by material + top-left with a size no larger than the font's. Test: 90 glyphs drawn one texel short.
- **Lines mixed two texts** where a tooltip (hbut) overlaps a HUD label (16xY/16xB): lines now join only glyphs of the same font. Test: "COMBO" in hbut over "Combo screen" in 16xB stays two lines.
- Accented letters (Mêlée) are written as Latin-1 instead of `?`.
- HUD slot labels (Cut, Cut Low, COMBO) are drawn twice with a small offset (two fonts) while they slide in, which gives many short catalogue variants; expected.

**Item tooltips too far away** (session 21:56, pid 23628, screenshots SBM_23628_001–004): once scaled, "Apple" showed in the cell below the apple. The game puts item tooltips 88 px below the cursor, which at 4K is inside the item's own cell (cells are ~228 px tall); scaling around the cursor doubled that gap to 176 px plus the doubled box. Item tooltips (the centred kind) now scale around **their own centre**, so they stay where the game puts them and only grow; corner tooltips still scale around the cursor tip (their gap grows with the cursor). Also: in menus a scaled tooltip is kept inside the 4:3 menu area, not just on screen ("Mundane Compass" in the rightmost column reached into the side bar at 300%). Test: item tooltip centres stay at the game's centre (+ the menu's cursor offset) unless pushed back inside; with the old anchoring it fails by ~166 px on all four captures. Session added as `session-2026-11-21-2156.log`.

## 2026-11-21: Message boxes; line joining by position

**`HudLayout=right` confirmed in game** (user, 22:18).

**Messages were not scaled** (session 22:13, pid 23036, `HudLayout=right`, screenshots SBM_23036_001–003): opening a chest or a door shows a one-line `0x00456ABD` box centred on the screen just above the HUD: 4K boxes at y 1791–1837, centred at x 1920 ("Empty." 74 px, "Locked." 79 px, "Gained object: Spade" 151 px wide). They are not at the cursor, so no rule took them. Now: in gameplay, a one-line box (40–52 px) whose centre is within 3 px of the screen centre is a message; it scales around its bottom centre (grows upwards, stays above the HUD) and only its middle text line goes with it (text centres 22–25 px below the top, as for tooltips). Fixed boxes in gameplay also stopped taking the HUD-mouse offset (that belongs to cursor tooltips only). Test: message boxes scale and keep their bottom centre; without the rule the session fails on captures 11 and 12.

**Line joining, corrected:** the "join only by font" rule from 21:45 split real lines ("Empty." came out as "BOEpty"/"Cwm" pieces): several fonts share identical glyph shapes, so the font of a decoded glyph is only the first font that has the shape. Lines now join by position only, but the line's centre and height are those of its first glyph (they used to grow with every glyph, which is what pulled the COMBO slot label into the "Combo screen" line). Test: a label 13 px above a line stays a separate line.

**Small box flashing beside HUD tooltips** (user, 22:41, `HudLayout=right`; session pid 15568): hovering bar buttons showed the game's small tooltip at its original (unmoved) position for a moment before the scaled one. Cause: the tooltip rules measured the box against the last cursor *sprite* seen, and the sprite is often drawn after the tooltip, so it is last frame's. While the mouse moves over the moved HUD the game cursor moves faster than the mouse (the bar is drawn at 0.75 scale), so last frame's sprite can be more than the 30 px window away and the tooltip is not recognised for that frame. Before 22:18 such a frame still got the HUD-mouse offset (a small box under the big one, hardly visible); since fixed boxes stopped taking it, it showed at the game's own position. Fix: the anchor is now the game's cursor of this frame, read from `0x3559114` (the sprite is drawn 2 px up and left of it: clicks show sprite 702/2558 vs game 704/2560, still and moving), with the sprite as fallback if no rule matches (menus not verified). Test (`live_cursor_test`): cursor jumps 500 px and the tooltip is drawn before its sprite: 180 px wide with the live anchor, 90 px (unscaled) with the sprite.

**Confirmed in game (22:48):** no more small-tooltip flash on the HUD with the live cursor anchor. Dev build zipped (`release/SoulbringerModern-0.2.0-dev.zip`, not a release: version stays 0.2.0-dev).


## 2026-11-21: Text layout code mapped (step 3, phase 2)

Static analysis of `SoulbringeVCnoeax.exe`. Every function below is byte-identical in `SoulbringeVC.exe` (the two exes differ in 1,163 `.text` bytes spread over 313 functions, none of them in the text code; checked function by function).

**Pipeline, top to bottom:**

```
screen loop / widget        sets the text object's box, position, font, string
  0x411634  auto-fit box    (only when the box rect is empty) measures the text, picks the box size
  0x549FC4  screen rect     box + position (+ offset), pushed inside the clip rect
  0x432094  draw paragraph  thiscall(text), ret 8: line by line, word by word
    0x434284  line start      x for the alignment (+0x1C0: 0 left, 1 right, 2 centre)
    0x4345A4  measure word    width of the word at index i (for wrapping)
    0x432820  draw word       thiscall(text, i, x, y, clip l,t,r,b), ret 0x1C: per character
      0x433714  draw glyph    thiscall(font, code, x, y, clip, layer, colour, 2 doubles), ret 0x34
        0x626480  add glyph   the only callers are 12 call sites inside 0x433714
          0x626720 -> 0x626960 -> 0x626AE4   copy 96 bytes into the batch record
0x635462 (per frame)  ->  0x42B024 glyph flush  ->  renderer AddTri (0x0042B0BC in logs)
```

Other direct callers of `0x433714` (text drawn character by character with their own pen code, probably edit fields and lists): `0x442E94` (called from `0x440824`, `0x449CA8`), `0x446380` (`0x4462FD`), `0x446C70` (`0x44636A`, `0x446C61`). All glyphs, whatever path, end in `0x433714` → `0x626480`.

**Font object** (0x30 bytes, constructor `0x4D9160`, load `0x681ED0` = thiscall(font, name, flag), ret 8; 32 call sites, one file read `0x628394` called only from `0x681F5E`, then a sort `0x628044`):

| Offset | Meaning |
|---|---|
| `+0x00` | file name |
| `+0x04` | records (32 bytes each, as in the file), sorted by code, binary-searched |
| `+0x08` | 1 = direct table present |
| `+0x0C` | direct table, 256 × 32 bytes, indexed `code << 5` (code < 256); `+4` = −1 when absent |
| `+0x14` | record count |
| `+0x18` | line height = max over glyphs of (y offset `+0x1C` + height `+0x14`), computed at load (`0x628453`) |
| `+0x1C` | loaded flag |
| `+0x20` | line gap, 1 (constructor) |
| `+0x24`, `+0x28` | kerning table and its count: 12-byte entries {code, pairs pointer, pair count}, pairs 8 bytes {code, adjust at `+4`}; read from the file after the records (the 104,198-byte tail of every 202-glyph font) |
| `+0x2C` | letter spacing, 0; set by `0x691F50` (16xy gets −1) |

Record fields as used: `+0x08` u, `+0x0C` v, `+0x10` width, `+0x14` height, `+0x18` rotated flag (0 in every shipped font), `+0x1C` (i16) y offset. Width accessor `0x6245C4` (returns `+0x10`), height accessor `0x623B84`, "has glyph" `0x413894`.

**The game already picks bigger fonts at high resolution:** `0x67FB79` `cmp [0x367370C], 1000; jl` (`0x367370C` = screen width, `0x3673708` = height): at 1000 px wide or more the three main fonts (`[0x35565DC]`, `[0x213F3E0]`, `[0x213F3E4]`) load `16xy/16xb/16xx` instead of `5pxy/5pxb/5pxx`. So 4K already uses the largest set (line height 15 px); there is nothing bigger to switch to. Line heights from the files: 5px* 10, 16x* 15, phil/hbut/mgrn/mred 17, magc 19, cred 35, numg/numr 13.

**Draw glyph `0x433714`** (`0x433880`–`0x4339B4`, two copies of the code for the direct and sorted tables): unclipped corners `x0 = x`, `y0 = y + yoff` (kept at `[ebp-0x3C]`), `x1 = x + width` (`[ebp-0x4C]`), `y1 = y0 + height` (`[ebp-0x48]`); clipped against the clip rect into `[ebp-0x214..-0x208]` (or `-0x224..-0x218`); empty → no glyph. Texels: **u = rec.u + (clipped x − x0), v = rec.v + (clipped y − y0)**, i.e. one texel per screen pixel (`0x433C7B`: u spans width `+0x10`, v spans height `+0x14`; the rotated path at `0x433A2B` swaps them — the 0x433A76 note in the phase 1 entry was that path). Then `0x626480` with the 96-byte corner block (`[ebp-0x1A4]`), material `rec+4`, colour, two doubles; the text system is `[0x1E4CFBC]`, `[0x1E4CFC0]` or `[0x1E4CFC4]` by the layer argument (0/1/2). Font pointer at `[ebp-0x20]`, record offset at `[ebp-0x38]`.

**Advance** (`0x432820`, after each glyph): `x += width + spacing(+0x2C) + 1` (`0x433562`: `8B 49 2C 8B 5D F0 8D 44 08 01`, `add [ebp+0xC], eax`); with kerning on (text `+0x1B8`, default 1) the pair adjust from the font's kerning table is added (`0x4333A4`: `8B 4D C4 03 C8 01 4D 0C`). The word loop stops at a space or the end.

**Space and wrapping** (`0x432094`): space width = width of glyph 0x20 (10 if the font has none). For each word: `w = 0x4345A4(i)`; if it is wider than what is left on the line (`edi`), break; else draw it and subtract. **Wrap width** = text rect width (`+0x34 − +0x2C`). **Line step** (`0x432742`: `8B 59 18 03 59 20 03 D8`): font `+0x18` + font `+0x20` + text `+0x1DC` (extra leading, 0 by default) = line height + 1. The height still available (`[ebp-0x18]`, starts as text rect height − one line, `0x4321CE`) goes down by a step per line; below zero the rest is **not drawn** (fixed boxes cut text off rather than overflow).

**Text object** (constructor `0x4559D0`): `+0x00` UTF-16 string; `+0x0C..+0x18` clip/screen rect; `+0x1C..+0x28` box rect (local); `+0x2C..+0x38` text rect on screen (box + `+0x60/+0x64` position + `+0x68/+0x6C` offset); `+0x58` sizing mode (1; 3 = fixed width `+0x5C`, 200); `+0x1B8` kerning on; `+0x1C0` alignment; `+0x1C8` number of trial widths for auto-fit; `+0x1D0` draw mode (1 = wrapped); `+0x1D8` keep inside the clip rect; `+0x1DC` extra leading; `+0x204` character remap table (6-byte entries, mode `+0x1C4`); `+0x208` font.

**Box sizing** (`0x411634`, called from `0x432094`/`0x549FC4` when the box rect is empty): measures the whole text (longest line, longest word); if one line fits in the clip width the box is (0, 0, width, height) with the height from `0x413A64` (lay out at a given width, return the height); otherwise it tries `+0x1C8` widths for the best shape. So **tooltip and label boxes come from the font metrics**; nothing is hard-coded per box.

**Tooltip drawing** (inline in every screen loop: `0x4285A0`, `0x429160`, `0x42CB10`, `0x430730`, `0x435650`, `0x437ED0`, `0x439570`, `0x43BBC0`, `0x43F770`, `0x443CD0`, `0x4493D0`; example `0x431333`–`0x43157F`): the tooltip is the text object `[0x1E4AF60]`, shown when `[0x1E4AECC]`; its position = cursor + (`[0x1E4AED4]` × W/768, `[0x1E4AED8]` × H/512) (constants `0x3678DF8` = 1/768, `0x3678E00` = 1/512), set per kind: (0, 26) at `0x42C38C`, (8, 36) at `0x43E2A2`. The box is the text rect from `0x549FC4` grown by **W/200 × H/154** (19 × 14 px at 4K: 18 px hbut text + 2 × 14 = the measured 46 px), built by `0x4572B8` and drawn by `0x456A50` (the `0x00456ABD` draws in the logs), alpha `[0x6B8144]` × `[0x3678E08]`; then `0x432094` draws the text. **Box margins and cursor offsets are already proportional to the screen**; only the text is not.

**What this means for the design.** Every measurement (advance, word width, wrapping, alignment, box auto-fit, line step) reads the font's record widths/heights and `+0x18`/`+0x20`/`+0x2C`; only `0x433714` also uses them as the texture rectangle. So instead of patching each measurement:

1. **Scale the font metrics once, after load:** replace the call at `0x681F5E` (`E8 31 64 FA FF`, call `0x628394`) with a call to a proxy function that calls the original, then multiplies each record's width, height and y offset (both tables), `+0x18`, `+0x20` and the kerning adjusts by s, keeping the original sizes in a side table. Letter spacing (`+0x2C`, set later by `0x691F50`) scaled at the setter or ignored (±1 px). Fonts loaded before the proxy is in place must be scaled in place (known globals above; per-screen fonts are loaded later through the same call).
2. **Fix the texels at the one place they are made:** hook `0x626480` (entry `53 8B DC 83 EC 08 83 E4 F0 83 C4 08`, a 6-byte stolen prologue; every caller is `0x433714`, so ebp at entry is its frame). For each of the 4 vertices: u = u_game − (x − x0) + (x − x0)/s, v likewise with y0 (x0 = `[ebp+0xC]`, y0 = `[ebp-0x3C]`), because the game wrote u = rec.u + (x − x0). The glyph's quad then has the scaled size and the original texture rectangle, clipping included. (Alternative: 12 call-site patches inside `0x433714`, same code.)
3. Nothing else for one-line text: advances, word widths, wrap, alignment, auto-fit boxes and line steps follow from the scaled metrics; box margins and cursor offsets already scale with the screen. Fixed-size boxes (rect set by code) wrap more lines and cut off what does not fit (phase 4: grow, or cap s).

Risks found: menus at the original 4:3 positions get larger text from the game (the proxy only moves menu glyphs, as now); the 5 secondary `0x433714` callers do their own pen work from the same (scaled) metrics; hit tests on text (edit-field caret) read the same metrics, so they stay consistent. To be checked in phase 3: whether any fonts are loaded before the renderer DLL (log at the hook and at attach), and that no code reads font metrics for something that must stay unscaled.

## 2026-11-21: Text hook (step 3, phase 3), built behind `[Debug] TextHook=1`

**What it does** (`src/text_scale.inc`, hooks in `soulbringer_modern.c`, off by default): with `TextHook=1` the game draws its own text at `TextScale`, and the proxy's tooltip stretching is switched off (`g_cfgText` = 100 internally). Three patches, each applied only if the original bytes are there (or our own patch from an earlier load), all removed when the DLL unloads:

| Address | Original | Patch | Purpose |
|---|---|---|---|
| `0x626480` (add glyph entry) | `53 8B DC 83 EC 08` | `E9 rel32 90` → `tx_glyph_thunk` | rewrite the 4 texel pairs, replay the 6 bytes, jump to `0x626486` |
| `0x691F50` (letter-spacing setter) | `56 8B 44 24 08` (+ `89 41 2C 83` checked) | `E9 rel32` → `tx_spacing_thunk` | `font+0x2C = value × s` for fonts we scaled |
| `0x681F5E` (call font read) | `E8 31 64 FA FF` | `E8 rel32` → `tx_load_thunk` | call `0x628394`, then scale the font |

The add-glyph patch goes in first and the install stops if any check fails: a scaled font without the texel rewrite would show the wrong part of the font texture. Fonts already loaded when the DLL starts are found through the 18 globals that hold font objects (stored right after the constructor `0x4D9160`) and scaled in place.

**Scaling a font:** the font's name (`+0`, e.g. `16xB.fnt`) picks the file in `data\`, read once at install; every record must match the file (by code and texture corner; the files hold several spaces with code 0x20, so records are matched by content, not by code alone), either as loaded (→ scale) or already scaled by s (→ an earlier copy of the DLL did it: only registered). Anything else is left alone and logged. Scaled: width, height and y offset of each record in the sorted table and the direct table, every kerning adjust; then line height = max(y offset + height) of the scaled records, line gap = s, spacing = s × the unscaled spacing kept per font. These three are recomputed rather than multiplied because **the game reloads fonts into the same object** (per screen, and 5px → 16x at ≥ 1000 px): `0x628394` refreshes the records and kerning but keeps `+0x18` as a running maximum and leaves `+0x20`/`+0x2C` alone, so multiplying would compound on every reload.

**Texel rewrite:** at add-glyph entry ebp is still `0x433714`'s frame (the only caller; the return address is checked): unclipped corners x0 `[ebp+0xC]`, y0 `[ebp-0x3C]`, x1 `[ebp-0x4C]`, y1 `[ebp-0x48]` (written only at `0x4338C5`–`0x4338E5` / `0x433980`–`0x4339A0`). The game wrote u = rec.u + (x − x0), so rec.u = u − (x − x0) from any vertex; the glyph's file size is looked up by (material, u, v) (2,700 keys from the 16 files, none ambiguous) and each vertex gets u = rec.u + round((x − x0) × w / (x1 − x0)), v likewise. A glyph whose quad equals its file size (an unscaled font) is left as it is, so a font the hook missed is drawn small but correct, never garbled.

**Spacing detail:** the advance is width + spacing + 1, or width + spacing + kerning adjust when the pair is in the font's kerning table (the files have full 114×114 tables for ASCII, adjust 1 for almost every pair in the 16x fonts, −7…1 in cred/magc/phil). The adjust is scaled, the constant 1 of the unkerned path is not (code, not data): characters outside the kerning table (accented letters) keep a 1 px gap.

**Tooltip rules** (`ui_layout.inc`) follow the game's larger text (`g_gts` = s while the hook is in, 1 otherwise): a one-line box may be up to 52 + 20(s − 1) px tall (46 px at s = 1: 18 px text + 2 × 14 margins), a corner tooltip may sit up to 50 + 24(s − 1) px above the cursor, and a tooltip's text line is the box less its 14 px margins (identical to the old 14–32 px band at 46 px). Needed so the HUD-mouse offset still finds the cursor's tooltips; with `TextHook=0` nothing changes.

**Tests** (offline, with the fonts): every glyph of the 16 fonts loaded, scaled at 150/200/300% and drawn as `0x433714` draws it, plus clipped glyphs; scaled once; reload into the same object scaled once; 100% unchanged; mutation (no texel rewrite) caught; a 64 px game-drawn tooltip is recognised. All session replays still pass. The phase 1 decoder is unaffected (texels stay the originals).

**Not handled yet:** fixed-size panels cut text off (phase 4); HUD slot labels may outgrow their art (phase 5); `TextScale=auto`. Deployed to the game folder with `TextHook=1` for the first in-game session (DLL SHA-1 `1cca3689…`).

## 2026-11-21: First `TextHook=1` session; Stock mode

**Session 23:5x (pid 10900, `TextHook=1`, `TextScale=200`, `HudLayout=right`):** installed on both renderer loads, all 28 font loads scaled (phil, hbut, magc, mgrn, mred, cred, numg/numr, 5pxb/5pxr, 16xb/16xx/16xy/16xB; line heights 15 → 30, 17 → 34 …), no crash, no "not scaled"/"already loaded" lines (every font is loaded after the renderer DLL starts). The decoded catalogue shows the right words at twice the size ("Load Game" 159 px wide, "Madrigal Inn", "Cut Low", "COMBO"), so the texel rewrite picks the right glyphs. **User: the text is larger but hard to read, some letters look garbled.** Most likely the texture filter: each texel of the font texture now covers 2×2 screen pixels and is sampled bilinearly, which blurs the glyphs and, at their edges, blends in texels of the neighbouring glyphs in the font texture (the original 1:1 mapping never sampled across a glyph edge). No screenshots from that session; next: reference screenshots of the stock game at 4:3 and the same screens with `TextHook=1`, then point sampling for text and/or keeping the sampling inside each glyph's rectangle.

**`[Debug] Stock=1`:** for those reference screenshots: forces `Widescreen=0`, `Layout=0`, `MaxAspect=0`, `CursorScale=100`, `HudMouse=0`, `TextScale=100`, `TextHook=0`; `Log` and `ScreenshotKey` still work (the DirectInput hook only watches clicks for the log when `HudMouse` is off). Logged as `STOCK mode` at load.

## 2026-11-22: Font legibility: decision and HD-font research

**Finding (user, 1024×768 stock):** the original fonts are hard to read even at the resolution they were made for; ddraw settings (integer scaling, font anti-aliasing, MSAA) do not help, because the letters are small baked bitmaps (journal text ~9 px tall, thin strokes, colour fringes inside the glyph images). Enlarging them (`TextHook`) can at best reach "1024×768, but bigger". Mockup (`text_options_mockup.png`, sent to the user): bilinear 2.8×, nearest 3×, and the same line redrawn from TrueType fonts; only the redrawn version is clearly more legible.

**Font map** (from the decoded text at F11 in sessions 14296/3872, chart `font_chart.png`): `magc` main-menu buttons, conversations, save list, quit dialog (gold calligraphy); `phil` journal; `hbut` all tooltips, place names, HUD bar labels; `16xY` options labels, character stats, ENCUMBRANCE, HUD slot labels; `16xB` the selected HUD slot label; `mgrn`/`mred` names in the world (log only); `16xX`, `numg`/`numr`, `cred`, `5px*` not seen on screen yet.

**Decision (user):** redraw `phil` and `hbut` in an old-style serif (Cardo-like look; at runtime a Windows font chosen in the ini); `magc` enlarged only (keep its calligraphy, judge after); `16xY`/`16xB` left for later.

**How (plan):** keep the game-side layout (`TextHook`) and replace the font *textures*: draw each glyph of the chosen fonts from the TrueType font into a k× larger page at the same layout, so every glyph keeps its place and the normalised UVs the game computes still match.

**Research so far (static):**
- The renderer is reached through the export table; font pages are texture **slots 0x4E–0x51** (= the font materials). At startup the game creates ~113 slots with `CreateTexture(slot, desc)` (`0x678A5C`/`0x678ACC`), 256×256 (`desc+4`, `desc+8` = 0x100); slots 0x4E–0x51 get their own flags (`desc+0x14` = 0x40 or 0, `0x678A1B`–`0x678A65`). Pixels are uploaded later with `OverWriteTexture(slot, ?, pixels)` (3 args, cdecl).
- In the original renderer (`D3d7Lib_orig.dll`, base 0x10000000), the slot record is `[[0x100786CC] + 0x1B54 + 4*slot]`: `+0` source width, `+4` source height, `+8` surface size, `+0xC` bytes per source pixel, `+0x54` the DirectDraw surface. `OverWriteTexture` (`0x1000F380`) converts the source with `0x1000F880`, which **already resamples** when the source size differs from the surface size, then converts the pixel format (`0x1000F9D0`). So a larger source is possible if the slot is created larger; to be confirmed: the source pixel format and where the game gets the page pixels.
- **Probe (log only, deployed, SHA-1 `f83f979b…`):** with `Log=1` the DLL logs the create descriptor of slots 0x4E–0x51 and the renderer's slot record at each upload, and writes the first upload of each page to `<game>\SBM_fontpage_<slot>_<w>x<h>x<bpp>.raw`. Nothing is changed. Next: read the dumps, decode the format, render the pages, map each glyph rectangle to its font and code (the `.fnt` records), then build the replacement pages.

## 2026-11-22: Font page probe results; HD font plan written

**Probe session (pid 9640, `Log=1`):** slots 0x4E–0x51 are created with `desc` = width/height 256, `+0xC` 1, `+0x10` 4, `+0x14` 0x40, `+0x2C` 2, `+0x30` 0x10, `+0x34` → `0x1FFDBCC`; each is uploaded once with `OverWriteTexture(slot, 0, pixels)` from one shared buffer. The renderer's slot record: source 256×256, surface 256, **1 byte per source pixel**, formats 1 → 4, one mip level, flags 0x40. The dumps (`SBM_fontpage_<slot>_256x256x1.raw`) are 8-bit palette indices (66–120 distinct values per page, index 0 = empty on 47–91% of each page); the palette is the game's global 256 × RGB table at `0x1FFDBCC` (`SetGlobalPalette`, export table `+0x68`, filled by `0x5C3D70`). Drawn with the `.fnt` rectangles on top, every rectangle sits on its glyph.

**Checked from the font files:** the four pages hold all 16 fonts mixed (`phil`, `hbut`, `magc` each on 0x4E–0x50; 0x51 only `16x*`/`5Px*`); 2,700 distinct glyph rectangles; none is shared by two fonts or two codes, and **no two rectangles touch** (at least one empty texel apart). So (a) `phil`/`hbut` glyphs can be redrawn in place without affecting any other font, and (b) the earlier guess that bilinear filtering blended in neighbouring glyphs was wrong: it blends in the empty gap (blur plus a transparent edge).

**Texture coordinates:** the glyph flush multiplies texel coordinates by 1/256 (`0x3678458`…`0x3678488`), so a k×-larger page with the same layout is addressed correctly with no change to the game.

**Plan:** `docs/HD_FONTS_PLAN.md` (replaces text plan phase 7): create the four font slots k× larger (k = `TextScale`/100 rounded up, so a redrawn glyph is drawn 1:1 at its final screen size: no magnification, and no minification, which without mipmaps would make thin serif strokes shimmer), feed the renderer a k×-enlarged copy of the indices, then redraw the `phil`/`hbut` rectangles into the locked surface from a Windows serif font (GDI), in the surface's own pixel format, on every upload. Open points (surface size actually granted, surface pixel format and how index 0 becomes transparent, repeated uploads, `ViewTexture`) are settled by a second read-only probe before anything writes. Renderer texture calls added to `docs/RENDERER_API.md`.

## 2026-11-22: HD fonts: face and living plan

- **Face:** the user chose the old-style serif from the mockup, **Cardo**. It is not part of Windows; it is free under the SIL Open Font License, so it will be shipped with the mod (font file + licence text) and loaded privately for the game (`AddFontResourceExA`, `FR_PRIVATE`; nothing installed). Fallbacks: Constantia → Palatino Linotype → Book Antiqua (Windows old-style serifs). `FontFace=` can name any installed font or a `.ttf` in the mod folder.
- **Page scale** set to `TextScale`/100 rounded up (2 at 200%) instead of a fixed 4: the font pages have no mipmaps, so a page larger than needed would be minified at draw time and thin serif strokes would shimmer; at k = s each redrawn glyph is drawn 1:1 at its final size.
- **Renderer-build check:** reading the original renderer's slot record is guarded by a byte check of its `OverWriteTexture` code; on mismatch the feature turns itself off.
- **Living plan:** `docs/HD_FONTS_PLAN.md` section 5 is a step table (what Claude does, what input the user gives, exit check), updated after every step: 1 surface probe (session) → 2 offline generator + previews (user picks face/weight) → 3 larger pages without redraw (session: must look identical) → 4 redraw in game (session + F11, alt-tab) → 5 tuning (decisions, `magc`) → 6 release (final check). In-game checklists in `tests/README.md`.

## 2026-11-22: HD fonts step 1: surface probe built

**What:** `src/font_probe.inc` (moved the page probe there and extended it), debug only (`Log=1`), read only. The DirectDraw surface is taken from the renderer's slot record (`+0x54`) only when the record is consistent (sizes 1–4096, 1–4 bytes per pixel) and the object's vtable is readable with non-null entries up to `Unlock`. Inspection runs at the renderer call after `CreateTexture`/`OverWriteTexture`, when the renderer has finished.
- After create and after each upload: `GetSurfaceDesc` (size, pitch, mips, pixel format flags/bits/masks, caps, colour-key flag), `GetColorKey(DDCKEY_SRCBLT)`; the slot record after create (surface size actually granted, open point 1 later).
- Every upload: FNV-1a sum of the source indices and of the converted top level (locked `DDLOCK_WAIT | DDLOCK_READONLY`), "same as before"/"differs" against the previous upload (open point 3).
- First upload per slot: converted surface to `SBM_fontsurf_<slot>.raw` (64-byte `SBMS` header: slot, size, row bytes, bits, pixel format flags, RGBA masks, colour key, upload number; then rows), and the palette from the create descriptor `+0x34` to `SBM_palette.raw`.
- Every frame (`StartScene`): `IsLost` of each font surface, changes logged; two frames after a restore the surface sum is compared with the last upload ("content kept" / "CONTENT DIFFERS"): open point 8, early.
- Other slots (first 3 `EndTextureCreation`s after the font pages exist): one line per distinct (source format, surface format, bytes per pixel, mips) with the DirectDraw format of one example (input for open point 2's fallback).
- Every `ViewTexture` (open point 4), `OsTaskSwitch` and `SetGlobalPalette` call; totals at unload.
- `tools/font_surface.py`: decodes the dumps with their own masks/colour key, compares every texel with `palette[index]` (quantised to the masks), reports how index 0 is encoded (alpha / key), writes colour-over-checkerboard and alpha PNGs. `--selftest` (synthetic 4444-with-alpha and colour-keyed 565 pages) passes.

**Test (offline):** builds without warnings, imports unchanged (kernel32/user32 only, no `__chkstk`), `replay.py` ALL PASSED, `font_surface.py --selftest` PASSED. Deployed to the game root and `data\Stealth\Render\`.

**Next:** the user's short session (tests/README "Step 1"), then read the log and dumps, answer open points 2, 3, 4 (and 8), and update HD_FONTS_PLAN section 5.

## 2026-11-22: HD fonts step 1: surface probe results

**Session pid 16880 (22:10, `TextHook=1`, `HudLayout=right`):** main menu, load, journal twice; no crash. The second renderer load created and uploaded the four font slots; the first (hardware check) load created nothing.
- **Pixel format:** every font surface is 256×256, pitch 512, one level, **A1R5G5B5** (R `7C00` G `03E0` B `001F` **A `8000`**), caps `00401808` (texture | system memory | mipmap | complex), no colour key (`GetColorKey` → `E_FAIL`). The other 109 slots (code 1 → 4 ×51, code 4 → 4 ×62) use the same format.
- **Conversion:** `tools/font_surface.py` against the index dumps and palette: index 0 → `0x0000`, any other → alpha 1 and `c >> 3` per channel (truncation, not rounding). 100% of texels on all four pages; the reader now uses the truncation model.
- **Open points:** 2 answered (**1-bit alpha**: a redrawn, anti-aliased Cardo glyph cannot keep soft edges in this format; thresholded it would look jagged); 3 one upload per page, never repeated (same source buffer `1AF084E8`); 4 no `ViewTexture`; 8 not an issue: the textures are system-memory surfaces, which DirectDraw never loses (no `LOST`, no `OsTaskSwitch` calls in the session).
- **Static (renderer):** format codes are bit flags; the surface format is `desc+0x10` (code 4), looked up by code in the device's texture-format list (`[0x100785E4] + 0x3D0C`, 0x28-byte entries, code at `+0x24`, count `+0x44DC`), and the conversion goes source code → intermediate → surface code through two converter tables, so an 8-bit palette page can be written into any listed format. Surface size: next power of two, clamped to 256 only when `desc+0x30 & 0x80` (font pages have 0x10): a 512² page looks possible (step 3 checks). Details in RENDERER_API.

**Next:** a read-only step 1b that logs the device's texture-format list (code → pixel format). If it lists A4R4G4B4 or A8R8G8B8, step 3 asks for it in `desc+0x10` for the four font slots and the redraw keeps anti-aliased edges. Fallbacks: thresholded 1-bit edges (still sharper than today at k = 2), or our own texture for those slots.

## 2026-11-22: HD fonts step 1b: texture-format list probe built

`fp_formats()` in `src/font_probe.inc`, once at the first `EndTextureCreation` after the font pages exist (`Log=1`, read only): the device (`[orig+0x785E4]`) texture-format list (`+0x3D0C`, count `+0x44DC`) and the second list (`+0x3538`, count `+0x3D08`), each entry as code + DDPIXELFORMAT + the dword at `+0x20`; which list entry the font slot uses (record `+0x50`, confirms the entry layout); which format-code bits have a source decoder / surface encoder (`obj+0x102C` / `+0x10AC`); bytes per source pixel per code bit (`orig+0x2060C`). Counts above 50 are not read. Build `a5fea3e3…`, replay ALL PASSED; deployed. Next: user session (start, main menu, quit).

## 2026-11-22: HD fonts step 1b: texture formats

**Session pid 12556 (22:17, start → main menu → quit):** the device lists 15 texture formats (table in RENDERER_API): with alpha, **A8R8G8B8 = code 0x80** and **A4R4G4B4 = code 0x2**; also A1R5G5B5 (0x4, used by every game texture), X1R5G5B5, R5G6B5, X8R8G8B8, L8, A8L8, two bump formats and DXT1–5. Every listed code up to bit 16 has both a decoder and an encoder, so the game's 8-bit palette page can be written into A8R8G8B8 by the renderer itself. The font slot's record points at list entry 3 (code 4), which confirms the list layout. Code bits are `0x1000F7D0`'s highest-set-bit + 1 (code 1 → 1, code 4 → 3), matching the converter table indices.

**Decision:** step 3 creates slots 0x4E–0x51 with `desc+0x10` = 0x80 (A8R8G8B8): Cardo can keep 256 levels of edge coverage. Fallback A4R4G4B4 (0x2). Memory at k = 2: 512² × 4 B = 1 MB per page. Open: whether the text bucket is alpha-blended or alpha-tested (step 3 logs the render states). Open point 2 closed; plan section 5 updated. Next: step 2 (offline page generator and Cardo previews).

## 2026-11-22: HD fonts step 2: page generator and previews

**Code:** `src/font_pages.inc` (plain C, no Windows or C runtime; compiles for the DLL target with no imports, not included in the DLL yet):
- `fpg_base()`: k× page in A8R8G8B8, index 0 → 0x00000000, other indices → opaque palette colour, nearest (what the renderer does itself);
- `fpg_glyph()`: clears one k× rectangle and draws a coverage bitmap: centred, condensed with a box filter if wider than the rectangle, bitmap row `top` on the font's baseline (bottom of 'H': phil 14, hbut 12 texels from the line top), clipped to the rectangle, optional outline (dilated coverage) under the letter, non-premultiplied "over"; leaves the original glyph if none of the letter would land inside (happens to a few accents and `·`, whose original cells sit elsewhere);
- `fpg_colours()`: bright / dark / darkest colour of a font from its glyphs (phil: darkest = 5C442C, hbut: bright E0E0B0, dark 606048);
- `fpg_read_fnt()`: cells from a `.fnt` (record +0x10 = width, +0x14 = height confirmed by drawing them: the swapped pairing gives garbage).

**Tests:** `tests/fonts/test_font_pages.c selftest` (base mapping k = 1–4, nothing written outside the rectangle, baseline row, top clipping, condensing, empty glyphs, refused rectangles, "over") PASSED; `build` mode on the real pages for each face checks that no texel outside the phil/hbut rectangles and no texel of the other 14 fonts changes, every redrawn glyph has ink, and 'H'/'x'/'n' sit on the baseline: PASSED for Cardo Regular, Cardo Bold and Crimson Text SemiBold at k = 2 (377 / 377 / 375 glyphs redrawn, the rest kept).

**Previews** (`tools/font_preview.py`, at 4K pixel size on stock-screenshot backgrounds, magnified 2×): journal lines (phil) and tooltips/messages (hbut): "today" (original glyphs magnified bilinearly, as `TextHook=1` draws them) vs the three faces. Layout as in the game: rectangle widths, advance = width + 1, kerning ignored.

**Finding:** the original rectangles are tight around the original letters, whose ascenders and digits are cap-height. Matched to the original cap height, Cardo's ascenders (b d h k l), old-style digits (3 5) and J/Q tails stick out by ~2 texels and would be clipped flat. The tool therefore picks the largest size whose letters and digits fit (1 px tolerance, J/Q excepted): Cardo comes out at 80–85% of the original cap height, Crimson SemiBold 85–94%. Getting the full size needs taller rectangles, i.e. new phil/hbut metrics (y offset, height, page position) written by the text hook after load, with free space on the pages (they are 47–91% empty): a later step. Spacing looks loose because the letters keep the original widths (open point 5).

## 2026-11-22: HD fonts: Cardo Bold chosen

**Decision (user, 22:32, from the step 2 previews):** Cardo Bold for both `phil` (journal) and `hbut` (tooltips, place names, HUD bar labels), "for now". Cardo Regular and Crimson Text SemiBold (both SIL OFL, previewed) stay documented as options, with the Windows fallbacks Constantia / Palatino Linotype / Book Antiqua (HD_FONTS_PLAN section 3, "Face options"). Default setting becomes `FontFace=Cardo Bold`; the release will bundle `Cardo-Bold.ttf` with `OFL.txt`. Next: step 3 (font slots created k× larger in A8R8G8B8, no redraw yet: text must look exactly as today).

## 2026-11-22: HD fonts step 3: larger A8R8G8B8 font slots (built)

**What:** `src/font_hd.inc`, `[Debug] FontPages=1` (off by default; `FontPageScale=0` → `TextScale`/100 rounded up, 1–4; forced off by `Stock=1`). Runs before the early pass-through in `hook_pre`, so it works with `Log=0` too.
- `CreateTexture(slot 0x4E–0x51, desc)`: if the descriptor is the known one (256×256, source code 1, surface code 4, no 0x20/0x80 size flags at `+0x30`) the argument is replaced by our copy with width/height 256k and surface code 0x80 (A8R8G8B8). The game's own descriptor is not touched.
- `OverWriteTexture(slot, 0, pixels)`: if the slot was created by us and the renderer's record says source 256k × 256k at 1 byte per pixel, the pixel argument is replaced by a k× nearest copy of the game's 256² indices (static 1 MB buffer, used inside the call only); otherwise the upload passes through unchanged (the renderer would otherwise read past the game's buffer).
- Renderer-build check once: 11 bytes at `orig+0xE930` (CreateTexture body) and `orig+0xF380` (OverWriteTexture body); on mismatch the feature logs and stays off. No code patches, nothing to undo at unload.
- `src/font_pages.inc` functions marked unused-ok so the DLL includes it without warnings (step 4 uses them).

**Render states (static, renderer):** the renderer's default state block sets ALPHATESTENABLE = TRUE with ALPHAREF = 0 (so any non-zero alpha passes), ALPHABLENDENABLE = TRUE and SRCBLEND/DESTBLEND from per-material tables (`0x1000BE80`…, `0x1000C680`…). Partial alpha should therefore blend, not be cut; confirmed only when step 4 draws real coverage.

**Test (offline):** builds without warnings, imports unchanged, `replay.py` ALL PASSED, `test_font_pages selftest` PASSED. Deployed (`e74d3f32…`) to both renderer folders; the test copy's ini got `FontPages=1`. In-game check: tests/README "Step 3"; with `Log=1` the surface probe dumps the 512² surfaces so `font_surface.py` can check the conversion.

## 2026-11-22: HD fonts step 3: checked in game

**Session pid 12740 (22:39, `FontPages=1`, `TextHook=1`, `Log=1`, 8 F11 screenshots: main menu, gameplay with world tooltips, inventory with item tooltip, journal twice):** `font pages: on, font slots 4E-51 at 2x (512x512 A8R8G8B8)`; each slot created 512×512, 32 bits, A `FF000000`, pitch 2048, caps `00401808` (system memory, as before); one `upload enlarged 2x` per slot, nothing passed through, no crash, clean unload. `font_surface.py` on the 512² dumps: 100% of texels equal `palette[index]` of the 256² page under nearest 2× (index 0 → alpha 0, others alpha 255). Screenshots at 1:1: "Load Game" (`magc`), journal title/entries (`phil`), "Mug of Ale"/"Bread" (`hbut` world tooltips), "Apple" (inventory), "Traveller" (`mgrn`) all correct, crisp (the 2× nearest page shows through: texel blocks instead of the previous bilinear blur), no fringes or boxes. Open point 1: the renderer grants the larger size and the requested format. Next: step 4, GDI redraw of `phil`/`hbut` into the surface after each upload.

## 2026-11-22: HD fonts step 4: redraw in game (built)

**What:** `src/font_hd.inc` part 2, `[Debug] FontRedraw=phil,hbut` (needs `FontPages=1`; empty = off; forced off by `Stock=1`).
- At each upload of 0x4E–0x50 the game's 256² indices are copied (64 KB per page) and the palette from the create descriptor (`+0x34`) kept; once all three pages have arrived, at the next renderer call (the renderer has converted them) the pages are redrawn; any later upload redraws that page again.
- Face: `AddFontResourceExA(<game>\SoulbringerModern\fonts\Cardo-Bold.ttf, FR_PRIVATE)` while drawing (removed afterwards), `CreateFontA(-em, …, FW 700, ANSI_CHARSET, OUT_TT_ONLY_PRECIS, ANTIALIASED_QUALITY, "Cardo")`; `GetTextFaceA` must report the requested face, else Constantia → Palatino Linotype → Book Antiqua; every choice logged. GDI loaded with `GetProcAddress` (imports unchanged).
- Size: `fpg_fit()` (new in `font_pages.inc`, with a metrics callback; same rule as `font_preview.py`): the largest em ≤ the size whose 'H' matches the original 'H' × k at which letters and digits (J, Q excepted) overflow their rectangles by ≤ 1 px. Selftest with a synthetic face.
- Glyphs: `GetGlyphOutlineA(GGO_GRAY8_BITMAP)` (0–64 → 0–255, rows DWORD-aligned, origin.y = rows above the baseline), drawn with `fpg_glyph()` into a copy of the locked surface, which is checked to be 256k² A8R8G8B8 first; written back row by row with the surface's pitch. Styles as in the previews: phil darkest ink, no outline; hbut bright with the dark colour as a 1 px outline (alpha 220).
- Log (`Log=1`): `font redraw:` lines (file loaded, face GDI gave, size per font, glyphs redrawn/kept/refused per page).
- Release packaging: `dist/fonts/Cardo-Bold.ttf` + `Cardo-OFL.txt` (SIL OFL 1.1, David J. Perry) go to `SoulbringerModern\fonts\` in the zip; credit in `dist/README.txt`; `*.ttf binary` in `.gitattributes`.

**Test (offline):** builds without warnings, imports unchanged, `replay.py` ALL PASSED, `test_font_pages selftest` PASSED (now with `fpg_fit`). The GDI path itself can only run in game. Deployed (`c53923b1…`) with the font in the test copy's `SoulbringerModern\fonts\`; test ini: `FontRedraw=phil,hbut`.

## 2026-11-22: HD fonts step 4: first session showed the old letters; redraw moved before the upload

**Session pid 21528 (22:53, 7 F11):** the log was as planned (Cardo loaded privately, "GDI gave Cardo", phil and hbut at 23 px em, 135 + 129 + 115 glyphs redrawn on 4E/4F/50, 3 kept), and the surface dump of slot 0x50 taken after the redraw shows Cardo letters, but **the screenshots show the original letters, unchanged** (journal title, entries and quest names compared 1:1 with session 12740).

**Why:** the renderer keeps each slot's surface in **system memory** (caps `00401808`) and draws from a **video-memory texture cache** (`[obj + 0x1F54 + 4*i] + 0x3C`, set with `SetTexture` at device vtable `+0x8C`). The cache entry is assigned at `EndTextureCreation` (record `+0x60` = 0x4E for slot 0x4E at upload time, -1 right after create), and `OverWriteTexture` refreshes it from the surface right after unlocking (`0x1000F63D`: if record `+0x60 >= 0`, call `0x1000E7F0(slot, cache index)`). The redraw ran after the upload, so it only changed the system-memory copy.

**Fix (build `caefa1c8…`):** the page is composed *before* the upload and handed to the renderer as the upload's source, so the renderer's own cache refresh carries it. The font slots are now created with source code **0x80** too (A8R8G8B8, 4 bytes per source pixel per the `orig+0x2060C` table; decoder and encoder both exist), and each `OverWriteTexture` of 0x4E–0x51 gets our page: `fpg_base()` (the enlarged palette colours, index 0 transparent: identical to what the renderer made of the indices in step 3) plus, with `FontRedraw`, the GDI glyphs of that slot. Upload is swapped only if the record says 256k² source, 4 bytes per pixel, source code 0x80. Colours are taken from the first page (0x4E): offline, page 0x4E alone gives exactly the same phil "darkest" (5C442C) and hbut "bright"/"dark" (E0E0B0/606048) as all three pages. The em size is fitted once per font. No pending/next-call logic any more. Builds clean, replay ALL PASSED, selftest PASSED; deployed for a second session.

## 2026-11-22: HD fonts step 4: second session: Cardo on screen, but wrong colours in other text; fixed with Load

**Session pid 11068 (23:02, 14 F11):** Cardo letters on screen (journal, tooltips), but **the colours of the font pages were wrong everywhere** (user: "font colour altered in other areas of the menus and HUD"; journal ink blue). The surface dump of 0x4E shows why: the renderer's own conversion of an A8R8G8B8 *source* (code 0x80) reads each pixel's bytes as A, R, G, B: our `0xFF50BC5C` (bytes 5C BC 50 FF) became `0xFFBC50FF`, and alpha came out as 0 or 255 only (1-bit, from "non-zero"). So the source-format route is out.

**Fix (build `c9f45708…`):** back to step 3's upload (source = enlarged 8-bit indices, which the renderer converts correctly: 100% in step 3), then at the next renderer call: compose the page with `fpg_base()` (identical to the renderer's conversion) plus the redrawn glyphs, write it into the slot's system-memory surface, and refresh the renderer's video-memory copy exactly as `OverWriteTexture` does: `IDirect3DDevice7::Load(cache texture, NULL, surface, NULL, 0)` (device `[orig+0x21FC8]`, vtable `+0xAC`; cache texture `[[obj + 0x1F54 + 4*i] + 0x3C]`, i = record `+0x60`; checked readable, logged with its HRESULT). Since the system-memory surface holds the redrawn page, any later refresh by the renderer (cache eviction) keeps it too. Builds clean, replay ALL PASSED, selftest PASSED; deployed for a third session.

## 2026-11-23: HD fonts step 4 done (third version confirmed in game)

**Sessions pid 21168 (5 F11: journal ×2, inventory, world with "Knife" tooltip and "Gained object: Knife") and 6532 (1 F11), user: "the fix is working as intended":** log per page: `slot 4E: 135 glyphs redrawn, 3 kept` → `written, cached copy 78 refreshed (Load 00000000)`, 4F 129 → cache 79, 50 115 → cache 80; face "Cardo" from the private file; phil and hbut at 23 px em (cap-matched would be 29 / 26 px). Screenshots at 1:1: journal title, quest names and entry text in Cardo Bold, ink 5C442C, smooth anti-aliased edges (so the text is alpha-blended, not alpha-tested: the open risk is closed); "Knife" tooltip in cream E0E0B0 with the dark outline; HUD labels ("Cut", "Cut Low"), the green `mgrn` message and other fonts in their original colours. No crash, clean unload.

**Seen for step 5 (tuning):** letters ~80% of the original height and loosely spaced (original widths); tops of some ascenders and J clipped by the original rectangles (visible in "Journal" and "Off"); "u" reads close to "n" at this size. No `LOST`/`OsTaskSwitch` lines in either session, so alt-tab is still unconfirmed with the redraw.

## 2026-11-23: alt-tab confirmed; text still too small at 4K; page scale now 1, 2 or 4

**User:** alt-tabbed to the other monitor and back during the step 4 sessions: the Cardo text stayed (the redrawn page lives in the system-memory surface the renderer reloads from). Verdict: "the text is still too small, it needs to be enlarged more for 4K".

**Change (build `c1d4efa0…`):** the page scale k is rounded up to a power of two (1, 2 or 4): `TextScale` 250 or 300 gives k = 3 by the old rule, and the renderer would have made a 1024² surface for a 768² page (resampled upload, and the redraw refuses a surface that is not 256k² A8R8G8B8). Offline at k = 4: Cardo Bold phil 46 px / hbut 44 px em, build checks PASSED. Test ini: `TextScale=300` (k = 4, text drawn at 3×, the 1024² page sampled at 0.75). Two levers for size: `TextScale` (all text and its layout grow; wrapping/overflow in fixed panels is the known risk from TEXT_SCALING_PLAN) and, independently, the ~20% the redrawn letters lose inside the original rectangles (needs new phil/hbut metrics).

## 2026-11-23: one text size per kind of text

**User, after a session at `TextScale=300`:** "much more readable at 300%", but a blanket 300% breaks or cuts off text in other places (options menu, journal tab); wants a separate size per major kind of text.

**Change (build `fffbfc02…`):** `[UI] JournalTextScale`, `TooltipTextScale`, `MenuTextScale`, `TitleTextScale`, `NameTextScale`, `SmallTextScale`, `NumberTextScale`, `CreditsTextScale` (percent, 50–600, 0/missing = `TextScale`). The text hook already scaled each font object on its own (`tx_scale_font(font, pct)`; glyph texel fix and spacing setter use the scale registered per font), so the kind is mapped from the font file: phil → Journal, hbut → Tooltip, magc → Menu, 16xB/X/Y → Title, mgrn/mred → Name, 5px* → Small, numg/numr → Number, cred → Credits (`g_fontKind[]` in td_file order). Logged per font (`text hook: loaded font … at N%`) and once at install. `g_gts` (tooltip box rules in ui_layout.inc) follows TooltipTextScale; without the text hook the proxy's tooltip stretching uses TooltipTextScale. The font page scale k uses the largest of all sizes. Stock=1 resets them. Builds clean, replay ALL PASSED.

**Test ini:** `TextScale=200`, `JournalTextScale=250`, `TooltipTextScale=300`, `NameTextScale=300`, the rest 0 (= 200, as before 300 was tried).

## 2026-11-23: HD fonts step 5: own metrics for phil and hbut (built)

**Why:** inside the original glyph rectangles Cardo only fits at ~80% of the original letter height, with the original widths (loose spacing) and clipped ascenders/J. The user asked to go ahead with taller cells and the face's own spacing.

**How (build `469ae7bc…`):**
- `src/font_pages.inc` (plain C, tested offline): `fpg_choose_em()` — the largest em whose letters/digits/J/Q/()/,;/ fit the font's original line box (tallest ascender + deepest descender ≤ line height L = 17) and whose 'H' is no taller than the original 'H'; baseline kept where possible (phil 14 → 13 at k = 2, 12 at k = 4; hbut 12). `fpg_new_cells()` — one cell per glyph: width = the face's advance rounded to texel units (letter spacing 0; ink up to one unit wider, e.g. f, is condensed), height = the ink inside the line box, the lowest cell stretched to L so the font's line height stays 17; ink offset = left bearing plus half the advance rounding. `fpg_occupy()` / `fpg_pack()` — first fit, tallest first, into the free space of pages 0x4E–0x51 with a 1-texel gutter around every glyph of the other 14 fonts and every new cell (summed-area table), never on a top-left corner another glyph already uses (texel-fix keys stay unique). `FpgGlyph.left1` places ink at a given offset instead of centring.
- `src/text_scale.inc`: two optional hooks, `tx_convert_hook` (called for every font before it is checked and scaled) and `tx_own_hook` (letter spacing 0 in `tx_fields` and the spacing setter). Null in the replay harness.
- `src/font_hd.inc`: `fpg_own_layout()` from `tx_install()` (after the font files are read, before any font is scaled): GDI metrics (`GGO_METRICS`), layout, pack; on success the originals are kept, `g_txFile` gets the new cells (so the "same / already scaled" checks and a second copy of the DLL work), texel-fix keys and the log decoder learn the new rectangles, the space width becomes the face's. `fpg_convert()` rewrites a loaded phil/hbut font object's records (and the direct table) from original to new, zeroes its kerning and spacing. The redraw clears the old rectangles of moved glyphs and draws each glyph into its new cell (pages 0x4E–0x51 now all redrawn). Off with `[Debug] FontOwnMetrics=0`; any failure (no face, no size, cells do not fit) leaves the original cells.
- Tests: `test_font_pages selftest` (+ packing case) PASSED; new `layout` mode with FreeType metrics from `font_preview.py --own-metrics`: k = 2 phil em 29 px, hbut 26 px, k = 4 phil 57 px, hbut 52 px, 380 of 380 cells packed, gaps/overlap/line-height checks PASSED; `build` into the new cells PASSED (nothing outside old+new phil/hbut cells changed, other 14 fonts untouched, ink in every cell, baseline). Replay ALL PASSED, imports unchanged.

**Offline result (Cardo Bold):** phil cap height 95% (k = 2) of the original instead of 78%, hbut 100% instead of 83%; spacing natural, some ±1-unit rounding left ("so me"); sample lines 5–10% longer than the original, so a bit more wrapping.

## 2026-11-23: tooltip boxes kept off the cursor

**User:** own metrics "look better"; tooltip boxes overlap the cursor at the larger text sizes.

**Cause (logs pid 23892, 24928):** the game places a cursor tooltip at a fixed offset from the cursor, made for its 46 px box: HUD/world tooltips at (-17, -38) / (-17, -34), i.e. the box's top 38 px above the cursor and growing downwards. With the text hook at 300% the box is 82 px tall, so it reaches 44 px below the cursor and covers the 200% cursor (64 px). Item tooltips in the inventory are centred 70 px below the cursor and were clear (box top +70, cursor bottom +62).

**Fix (ui_layout.inc, build `fbc4c267…`):** for every cursor tooltip (corner or centred item tooltip), after scaling, compare the box with the cursor sprite (32 × 32 from the sprite's top-left, × CursorScale; both get the same layout shift, so compared before it). If they overlap: corner tooltips move up to end 6 px above the cursor (below the sprite if there is no room above), item tooltips move down to start 6 px below it (above if no room). The on-screen clamp now adds to that shift instead of replacing it and also runs when only the shift is set. Replay test `tooltip box vs cursor at 300% text, 200% cursor` (above / below at the top / item unchanged) PASSED; all replay tests PASSED with the fonts (`SBM_GAME_DIR`).

## 2026-11-23: the COMBO label moved with the tooltip again (fixed by font)

**User:** tooltip-vs-cursor fix confirmed. New report with 4 screenshots (session pid 24796): hovering the column's COMBO slot, the slot's own "COMBO" label is pulled along with the "Combo screen" tooltip (seen above, inside or below the box's text) — the same symptom as the "magnified word" bug fixed on 2026-11-21 (DEVLOG, session 21:12).

**Cause:** that fix took a glyph as tooltip text only if its centre lay 14 px or more inside the box's top and bottom (one-line tooltips: text centres 21–25 px below the top of a 46 px box; slot labels at 9–10 px). With the text hook at 300% the box is 82 px tall, the band grows to 18–64 px, and the label (centre ~51 px below the box top) falls inside it. Since the box is now moved off the cursor, the label moved with it (the hover log shows it decoded into the tooltip's line: "Combo screen" + "COMBO", "CoCOMBOscreen").

**Fix (build `e0621eef…`):** with the text hook on, every glyph's font is known: the texel-fix keys now carry the font (`TxKey.font`, td_file index; -1 when two fonts share a rectangle; the own-metrics cells are tagged phil/hbut), and `tx_glyph_font(mat, u, v)` finds it from the glyph's texture corner (min tu, tv × 256). A cursor tooltip only takes text in its own font, hbut (`tip_has`, `TIP_FONT`); text of other fonts inside its box stays where the game drew it. Unknown font (no text hook, clipped glyph) falls back to the band rule. Replay test "tooltip text by font at 300%" (box moved −52 px, its hbut text with it, a 5px label inside the box stays) PASSED, and FAILS with the rule removed; harness gained `b` (vertices with tu, tv). All replay tests PASSED.

## 2026-11-23: text kinds checked against what the game draws; settings renamed

**User:** the per-kind setting descriptions are not accurate; some settings change the same text as others, which makes fine tuning hard.

**Checked:** every decoded `text:` line of 11 sessions (2026-11-21..23), counted per font and string (table in TEXT_SCALING_PLAN section 3). What was wrong in the ini: `TitleTextScale` ("decorative capitals") is in fact the game's main interface font 16xY/16xB: the whole options menu, the character screen's labels and numbers, inventory stack counts / gold / encumbrance and the HUD column labels — that is why the options menu broke at 300%. `SmallTextScale` (5px) is the low-resolution version of the same texts, only loaded below 1000 px screen width (`0x67FB79`), so it did nothing at 4K. `NumberTextScale` (numg/numr) was never seen drawing anything (all numbers seen are 16xY or magc). `Name` also covers the messages above the HUD ("Gained object", "Empty.", "Locked."). `Tooltip` also covers place names.

**Change (build `a6da3a1b…`):** kinds by font, 7 instead of 8: Journal (phil), Tooltip (hbut), Menu (magc), **Interface** (16xY, 16xB, 16xX and 5px*), Name (mgrn, mred), Number (numg, numr), Credits (cred). `InterfaceTextScale` replaces `TitleTextScale` (still read if Interface is missing); `SmallTextScale` is gone (5px follows Interface). The ini describes each kind by what was seen on screen. Limitation stated in the ini: a kind changes every place its font is drawn (e.g. Interface = options menu + character screen + inventory numbers + HUD column labels: one font object, 16xY, serves all of them). Replay ALL PASSED. Test ini migrated (Interface 200 from Title, Small dropped).

## 2026-11-23: names under the cursor left their tooltip box

**User (screenshots, session 18:57, TextHook 300% / names 300%, cursor 200%):** hovering NPCs messes up the tooltip: an empty dark box above, the name under the cursor ("Emma" with the cursor over the E), "Shopkeeper" split into "hopke ... eper" with the end 170 px to the right. ("Traveller" and "Innkeeper" show no box: it is still fading in; the frame captures have it.)

**Cause (frame captures 8-11):** the name is drawn in font mgrn inside the cursor tooltip box (box 82 px tall, top-left at +11,-6 from the cursor sprite). The box overlapped the 200% cursor, so it was moved above it (as meant); but since the COMBO fix only hbut text belongs to a cursor tooltip, so the mgrn glyphs stayed under the cursor, and those whose batch reached past the HUD column's edge were laid out as column (`*G`, moved right with the column).

**Fix (build `a03fcda5…`):** the fonts of a cursor tooltip are hbut, mgrn and mred (`TIP_FONT(f)`); 16xY/5px labels under a box are still left alone. Replay test "name under the cursor (mgrn) at 300%" (the Shopkeeper frame: box and both name glyphs move by the same (0,-82); fails without the fix). ALL PASSED.

## 2026-11-23: docs brought up to date; per-place sizes planned

**User:** NPC name fix works; update all docs, and plan for decoupling fonts in certain places for finer size control and legibility.

**Docs:** TEXT_SCALING_PLAN phase 5 status and a new **phase 5b, per-place sizes** (why, the constraint that measuring and drawing share the font object's metrics, candidate splits per kind, three approaches: per font object by load site, per screen, per drawing function with a copied font object; steps starting with a logging session; risks). ROADMAP (phase 3 in game ticked, phase 5 progress, phase 5b item, HD fonts step 5 next), HD_FONTS_PLAN (font table corrected from the font map: 16xY is the main interface font; step 5 checked in game, next fonts to redraw), README (features: experimental per-kind text and Cardo; planned per-place sizes; known issue: a size setting changes every place its font is used), CLAUDE.md (current state and next step), tests/README (the three tooltip tests at 300% and the `b` harness command).

## 2026-11-23: per-place fonts: every text object carries its own font pointer (phase 5b, static analysis)

**Why:** the user wants finer control over which text is enlarged (phase 5b, per-place sizes). Before the planned logging session, the font loading and font use were mapped statically in `SoulbringeVCnoeax.exe` (`objdump -d`, hash checked); every site listed below is byte-identical in `SoulbringeVC.exe`.

**Finding 1: the font of a text block is a field of its text object, `+0x208`.** Every function of the layout code reads the font from there: layout `0x432300` (9 reads), draw word `0x432820` (7), measure word `0x4345A4` (1), line start `0x434284` (4), auto-fit box `0x411634` (9). Draw glyph `0x433714` gets the font from draw word. So measuring, wrapping, box sizing and drawing all use the one pointer in `+0x208`; a text object pointed at a different font object is laid out and drawn consistently in that font. (Next to it, `+0x204` is the character-mapping table found in phase 1.)

**Finding 2: fonts are shared only because many places copy the same pointer into `+0x208`.** 109 instructions write `[reg+0x208]`; by the font they store:

| Font (object global) | Assignments | Functions |
|---|---|---|
| `16xy` (`0x35565DC`) | 28 | 25: `0x41E910` (×2), `0x424758`, `0x424CA0`, `0x429160`, `0x42CB10`, `0x430730`, `0x435650`, `0x437ED0` (×3), `0x43BBC0`, `0x43F770`, `0x443CD0`, `0x447020`, `0x4493D0`, `0x44CD50`, `0x617984`, `0x63E88C`, `0x648CA0`, `0x64D0B0`, `0x64EF20`, `0x656EF0`, `0x65DEB0`, `0x664610`, `0x66B2E0`, `0x670750`, `0x68A3A0` |
| `magc` (`0x213F3D8`) | 25 | `0x64541C`, `0x64EF20`, `0x65DFD0`, `0x664610`, `0x66B400` |
| `hbut` (`0x213ACF4`) | 13 | `0x42BEE0`, `0x42ED50`, `0x435320`, `0x437B20`, `0x43B880`, `0x43DEA0`, `0x442800`, `0x445960`, `0x4493D0`, `0x555140` |
| `16xb` (`0x213F3E0`) / `16xx` (`0x213F3E4`) | 4 / 2 | `0x41E910`, `0x424758`, `0x63E88C` |
| `phil`/`hbut` "current" (`0x1E4B06C`) | 3 | `0x648DC0`, `0x64D410` |
| `16xB` (`0x3559104`, its own object) | 1 | `0x45C158` |
| `numg` / `numr` | 1 / 1 | `0x45C468` |
| `mgrn` / `mred` (`0x213ACF0` / `0x213ACF8`) | 1 / 1 | `0x555140` |
| `hbut` (`0x213F3DC`) | 1 | `0x43BBC0` |
| from arguments, locals, fields, or 0 | ~30 | `0x41C63C`, `0x435650`, `0x5967A0`, `0x455934`, `0x5BE9D4`, `0x5EDBD4`, `0x5F1810`, others (not yet traced) |

The 26 direct `16xy` sites are one instruction each, the pointer read straight from the global: 24 × `8B 15 DC 65 55 03` (`mov edx,[0x35565DC]`) at `0x424765`, `0x424CE8`, `0x4291A8`, `0x42CE18`, `0x430798`, `0x43580B`, `0x437F1A`, `0x439618`, `0x43BC88`, `0x43F7E8`, `0x443D38`, `0x4471BB`, `0x449448`, `0x44CD98`, `0x617B48`, `0x648CE8`, `0x64D0F8`, `0x64EF68`, `0x656F38`, `0x65DEF8`, `0x664658`, `0x66B328`, `0x670798`, `0x68A418`; and 4 × `A1 DC 65 55 03` (`mov eax,[0x35565DC]`) at `0x43AA87`, `0x6409D2`, `0x41E939`, `0x41E9D0`. Each is followed within a few instructions by `mov [ecx+0x208],reg`, usually then `call 0x411634` (auto-fit).

**Finding 3: the menu panels are built once, at startup, into a global text-object table.** `0x4248C4` calls the panel builders one after another (`0x429160`, `0x42CB10`, `0x430730`, `0x437ED0`, `0x43BBC0`, `0x435650`, `0x43F770`, `0x443CD0`, `0x4493D0`, `0x447020`, `0x424CA0`). Each loops over its items: text object = `[0x3576878 + 0x94 × index]`, `+0x208` = `[0x35565DC]`, auto-fit. Which builder is which screen is not known yet (no strings in them; the text comes from the language data).

**Finding 4: `0x41E910` is most likely the HUD column move labels.** It loops over 10 items (`cmp ebx,0xA`) and picks the font per item state: `16xy` normally, `16xb` or `16xx` otherwise (state word `[esi+0x365B0C2]`). This matches the column labels seen in the logs (CUT in 16xY, the selected CUT LOW in 16xB). To confirm in game.

**Finding 5: several fonts already have more than one object.** Font loads (`0x681ED0`, 32 sites): `hbut` into 6 objects (`0x213F3DC`, `0x213ACF4`, the "current" `0x1E4B06C`, `0x1E4EF84`, and two built in objects at `0x67749B` and `0x687FC2`), `magc` 2 (`0x213F3D8`, `0x1E78684`), `phil` 2 (`0x1E4B06C` at `0x6483BA` and `0x66B48F`), `mgrn`/`mred` 2 each (`0x213ACF0`/`0x213ACF8` and fields `+0x14`/`+0x10` of an object at `0x674823`/`0x674891`), `cred` 3, `16xB` (`0x3559104`, separate from `16xb` `0x213F3E0`), `5pxy` 2 (`0x35565DC` and `0x6F1774` at `0x53179E`). Two loads go into stack locals (`0x4D0C15`, `0x4D764E`). The main set (`0x67F950`, called from `0x588324`) loads 16xy/16xb/16xx or 5pxy/5pxb/5pxx into the same three objects by screen width.

**Finding 6: nothing compares font pointers.** The other 16xy reads pass it as an argument to text-creating functions (`[esp+0x10]` next to `[0x35565E8]`: `0x58A4F2`, `0x648250`, `0x660176`, `0x66B4DD`, `0x66B65E`, `0x670921`, `0x670A16`, `0x689921`; `[esp]` at `0x657259`, `0x67B4E9`), call the letter-spacing setter (`0x67FBAA`, `0x67FC4F`, `0x67FCF4`: all three call `0x691F50` with −1 on the 16xy object), or are the load itself. No `cmp` against a font global was found, so a place given a copy of a font is not treated differently.

**Consequence for phase 5b:** approach 3 ("per drawing function") needs no entry/exit hooks. A place can be given its own font by changing the 4-byte address in its `mov reg,[0x35565DC]` to a proxy-owned pointer to a **copy of the font object** (same instruction length, original bytes verified, restored on unload). The copy is made when the game loads the font (`0x681F5E`, already hooked) and refreshed on every reload; the text hook already scales per object, so the copy gets the place's size, and the texel fix, spacing and own-metrics work per object. Approach 2 (rescale per screen) is not needed. Same pattern for `magc`, `hbut`, `mgrn`/`mred` sites; places that receive the font as an argument (the `[esp+0x10]` sites) need the argument site patched instead. Plan rewritten: TEXT_SCALING_PLAN phase 5b.

**Open:** which builder/site is which screen (options menu, character screen, inventory numbers, save list, conversations); whether the main fonts are loaded before `0x4248C4` builds the panels (the copies must exist by then); the ~30 assignments from arguments and fields.

## 2026-11-23: per-place fonts, step 1: logging build (built, not yet run in game)

**What (build `72667006…` SHA-1, `[Debug] FontPlaces=1`, needs TextHook=1):** every one of the 28 places that copy the interface font 16xy into a text object gets its own copy of the font object, still at InterfaceTextScale, so the screen should not change; with `Log=1` the log names the font object behind every new string, to fill in the place map.
- `src/font_places.inc` (plain C, shared with the replay harness): the site table (address, global, imm32 offset), `fp_copy` (deep copy: 0x30-byte object with the name shared, own records, direct table, kerning entries and pairs), `fp_refresh` (copies every site whose global holds the object just loaded), `fp_place`, `fp_spacing` (the copies follow the spacing setter). Copy memory comes from `VirtualAlloc` (new import) and is never freed: text objects may keep a copy's address after this DLL unloads.
- `soulbringer_modern.c`: the font-load thunk also passes 0x681ED0's frame, so `tx_after_load` knows the load site (`[ebp+4] − 5`, logged as "loaded (by XXXXXX)"); for an object a site reads, the copies are made **before** the original is scaled (fresh from the file), then the original and every copy are scaled by the text hook as usual ("copy for place XXXXXX" lines). The first time copies exist, each site's imm32 is changed to the address of its slot in this DLL (`g_fpSlot[i]` = its copy), after checking the opcode (`8B 15` / `A1`) and that the imm32 is the global (or an address outside the exe, left by an earlier copy of the DLL); a site that does not match is skipped and logged. All restored first thing in `tx_uninstall`. Until the first load every site reads the original, so no instruction can ever read an empty slot.
- Order checked in the last session log (pid 22388): no font is loaded before the text hook installs ("already loaded" never appears), and the panels can only take the pointer after the font object exists (`0x67F950` stores the global right before the load). If a place still shows text in the shared original, its log lines say `16xy obj … by 67FBA4`.
- Place log (`Log=1`): at add glyph (ebp = 0x433714's frame: `[ebp+8]` character code, `[ebp+0xC]` pen x, `[ebp+0x10]` pen y, `[ebp−0x20]` font, `[ebp−0x4C]` right edge) glyphs of one font object on one pen line join into a string (a gap over line height/3 = a space); each new (object, string) pair is logged once as `place: 16xy copy@4291A8 "…"` or `place: <font> obj <address> by <load site> "…"` (up to 7,000).
- `text_scale.inc`: registry raised to 128 font objects (originals + 28 copies).

**Tests:** new replay test "font places" (harness `O`): 28 deep copies equal to the original and unshared; original 200% / copies 150% and 300% scale independently (widths, line heights, kerning, setter spacing); a reload refreshes the copies in place and scales once; places map back; a shallow-kerning mutation fails; every site's bytes checked in both exes (a wrong site address fails). Replay **ALL PASSED**, `test_font_pages selftest` PASSED, build without warnings; imports: VirtualAlloc added.

**Replay fix (before this change):** the replay's tooltip-position checks did not know the 2026-11-23 rule that moves a box off the enlarged cursor, so the four text configurations failed 208 captures on the unchanged code (expected box 26–30 px lower than drawn; item tooltips 16 px). The checks now expect that move (corner tooltips end 6 px above the 200% cursor, below if no room; item tooltips start 6 px below it), and nothing else.

**Deployed** to the game root and `data\Stealth\Render` (SHA-1 of both = build); test ini: `FontPlaces=1`. Next: the session in `tests/README.md` ("per-place fonts"), then the place map.

## 2026-11-23: per-place fonts: first sessions (pids 23508, 27032); 10 more places; conversation portrait flicker

**Sessions (build `72667006…`, FontPlaces=1, 13 F11 in 27032):** no crash, nothing looked different; `font places: 16xy.fnt … copied for 28 place(s)` then `28 place(s) now read their own copy (0 skipped)` right after the 16xy load at `67FBA4`, before any panel drew. Load sites of every font are now logged (`loaded (by XXXXXX)`): hbut `6721CF` (place names), `67F559` (cursor tooltips, 23 strings), `67FB12`, `687FC2`; magc `67FA95` (main menu, save list, quit dialog **and** conversations), `673092`; mgrn `67F5DA` (names over characters), `674891`; mred `67F4D8`, `674823`; phil `66B48F` (a new object every time the journal opens); 16xb `67FC49` (selected column label "CutLow").

**Place map (16xy copies that drew text):**

| Place | Strings seen |
|---|---|
| `41E939` | HUD column move label "Cut" (normal state) — confirms `0x41E910` = column labels |
| `41E9D0` | HUD column "-" (empty slot) |
| `68A418` | HUD column "COMBO" |
| `4471BB` | options menu: Music, Sound, Speech, FX, Effects, Gore, Blood, Tool Tips, Delay, Run Always, Text, High, Off/On, 25/40, Load Save Quit Resume |
| `64EF68` | options menu values and buttons (same screen, second builder) |
| `443D38` | map screen: "Map of", "Madrigal", "20 5" |
| `4291A8`, `670798` | "20 5" (with the inventory/map; to place) |

**Still drawn with the shared original (`16xy obj … by 67FBA4`):** character screen (Strength Speed Combat Health Magic, Hit Points, Mana, Level, Experience, Next, Advancement and their numbers 100/100, 9/9…), inventory (Encumbrance 14/200, Weight, stack counts), journal/map titles ("Journal", "Map of Madrigal", the map description). These places get the font as an **argument**, not by the `+0x208` store: 8 call the text-object initializer `0x6899F0` (5th argument → `[ebx+0x208]` at `0x689A10`) with `[esp+0x10] = [0x35565DC]` (`A1 imm32` at `0x58A4F2`, `0x648250`, `0x660176`, `0x66B4DD`, `0x66B65E`, `0x670921`, `0x670A16`, `0x689921`; `0x660176`, `0x66B4DD/0x66B65E` and `0x670921/0x670A16` sit in functions called by the panel builder `0x429160`), and 2 pass it as the first argument of `0x674ED0` (`0x657259`) and `0x677350` (`0x67B4E9`).

**Change (build `5f238f7e…`):** those 10 sites added to `fp_site` (field `how` = 1: passed as an argument); same same-length imm32 redirect, 38 places in all. Place log: a word gap is now a gap over line height / 6 (with /3, hbut and magc strings lost their spaces: "Characterscreen"). Test: argument sites must be the global's read followed by `mov [esp(+d8)],eax`; 38 sites checked in both exes; replay ALL PASSED. Deployed (both copies SHA-1 = build).

**Bug report (user, for the conversation-screen step):** in a conversation, the NPC's portrait flickers for a moment when the NPC's voice line ends and the next dialogue box appears. Not investigated yet; likely one or more frames where the conversation screen is not recognised (the portrait panel drawn unmoved / unpillarboxed for a frame) or the portrait's 3D model is drawn before the panel it is grouped with. To check with a frame capture around the box change (F9 during the transition, or AutoCapture).

## 2026-11-23: inventory stack count hidden behind the item model

**User (sessions pids 22252, 11948; F11 of the apple at rest and while it turns under the cursor):** the small stack count of a stacked item ("2" for two apples) is drawn **behind** the item's 3D model: at rest only its outline shows; as the apple turns, more of it appears.

**Measured (frame captures 11 and 14 of pid 11948):**
- The count is text in 16xY (Interface, 200%), at game (stretched) x 2313, y 935, glyph 14 × 20 px; the menu pillarbox maps it to x ≈ 2215–2229, y 935–955: the **bottom-left corner of the slot**, about 10 canvas units in from the slot's left edge and 30 px above its bottom. The game places it in canvas units (it scales with the screen), not at a fixed pixel offset.
- The apple (material 0x3F, `0x48EA4B`, rhw ≈ 0.333) spans x 2185–2381, y 791–980 after layout as it turns, so it sweeps over that corner. Its shape is right (≈ 1:1 with the stem; the models already use the Hor+ projection), so this is not a stretch bug in the layout.
- Draw order: the model's triangles are added and the first `RenderAllBuffers` (#356, from `0x429F2A`) follows; the text batch (#359) is added after and flushed by the next three `RenderAllBuffers` (`0x42A1B5`, `0x42A9F6`, `0x42AB5A`). Text is submitted later, yet ends up under the model, so either the model bucket (2, also the cursor's) is not drawn by the first flush but later, or the text fails a depth test against the model's z. Not settled yet.
- The 200% text grows from its top-left corner, i.e. towards the centre of the slot where the model is, so the larger text makes the overlap worse than in the original (where a 9 px digit sits closer to the corner).

**Options (to decide with the user):** (a) check the unmodified game (`Stock=1`) to see whether the original also hides the count; (b) a renderer probe: which buckets each `RenderAllBuffers` draws, and the depth states of the text and model materials; (c) keep the enlarged count anchored in its corner (grow away from the slot's centre) once its place is known; (d) draw the count after the models (bucket or depth change for that text only).

## 2026-11-24: UI 3D models are a third too big on 16:9 (cause of the hidden stack count)

**Reference session (pid 11940, `Stock=1`, game at 1024×768 scaled to a 2880×2160 desktop, 12 F11):** in the unmodified game the stack count "2" is always visible: it sits just past the apple's lower-left edge (and to its right when the apple turns), never under it.

**Measured (frame captures, sizes as a fraction of the screen height):**

| | 1024×768 stock | 3840×2160 mod | ratio |
|---|---|---|---|
| Inventory apple (material 0x3F) | 52 × 52 px = 0.068 H | 196 px = 0.091 H | 1.34 |
| HUD column weapon icon (material 0x3D) | 52 × 14 px = 0.068 H | 197 × 53 px = 0.091 H | 1.33 |

In canvas units (640×480) the apple is 32.4 wide in the original and 43.5 in the mod; the stack count is at canvas x ≈ 386 in both. So the game places the count the same way at any resolution, but **sizes the UI 3D models by the screen width** (square pixels, scale ∝ W, not by the 4:3 height like the 2D UI): on a 16:9 screen they are W/(4H/3) = 1.33× too big next to their slots and grow over the count. The Hor+ patch does not cause it (it changes the world camera's xscale only); stock 16:9 has the same scale.

**Fix (build `44426a20…`, `ui_layout.inc` `ui_models`):** each grouped model is now also scaled about its centre by the local slope of the mapping it is moved by: 4H/3W (0.75 at 16:9) in the pillarboxed menus and in the narrowed HUD layouts (split, right, center); unchanged where nothing is narrowed (stretched HUD, Layout=0, 4:3 screens). With Layout=0 and an aspect cap, the slope is the capped area's.

**Test:** replay checks that every model triangle in a 16:9 menu is scaled by 4H/3W (mutation: without the scaling, 252 captures fail); ALL PASSED. Deployed (both copies SHA-1 = build); test ini back to `Stock=0`. To confirm in game: inventory with a stack, at rest and while hovering.

## 2026-11-24: the stack count comes from a shared text-object pool

**User:** stack counts are now visible (model fix confirmed); asks for the count to be a little larger.

**Session pid 10752 (place log):** two places draw a stack count "2": `copy@66B65E` when the inventory opens (together with "Encumbrance"), and `copy@670A16` when the item's slot is clicked (canvas 404,43, the top-left slot).

**`0x66B400` is a pool builder, not one place:** it loads phil into a new object (`0x1E4B06C`), then creates **64 text objects** in a global array at **`0x1E4AF64`** (entry 0 at `0x66B4DD`, entries 1–63 in a loop at `0x66B65E`, `cmp eax,0x40` at `0x66B702`), each with the 16xy font via the initializer `0x6899F0`. Screens use fixed entries (e.g. `0x1E4AF68` = entry 1 from 9 places, `0x1E4AF98` = entry 13 from 10; `0x648DC0` resets a flag at `+0x1B4` of entries 20–39 in a loop at `0x64CF98`). So "Encumbrance", the stack counts and the character values come from different entries of one pool created by one instruction: the per-site copy cannot tell them apart; a per-entry font (set on the pool object's `+0x208` once the pool exists) can.

**Draw word `0x432820` keeps its text object at `[ebp-0x10]`** and calls draw glyph from `0x432D3F` (returns to `0x432D44`), so the glyph hook can name the text object of every glyph.

**Change (build `699245c7…`):** `place:` lines now also give the text object, its pool entry (`pool#k`) and the pen position of the first glyph (`… text 0F3A1240 pool#23 at 2215,935 "2"`); the same string from another text object is logged again. Next: a session with stacks in several slots to find the stack-count entries, then a per-entry size for them.

## 2026-11-24: plan: every font controlled per place; static scan of magc, hbut, mgrn, mred

**User goal:** fonts independently controlled per place for fine tuning and legibility (e.g. the menu font for the main menu vs. conversations), not only the interface font. Agreed order: (1) static pass for the other fonts, (2) per-place size mechanism + offline tests, (3) one session naming every place, with first interface settings, (4) ini settings named by place. Stack counts (shared pool) stay deferred.

**Scan (reads of each font global, classified by the next three instructions):**
- **magc** `0x213F3D8`: 33 reads: 15 `mov [reg+0x208]` stores, 5 argument pushes, 1 write (the load), **12 other**: `mov edx,[0x213F3D8]` at `0x64575F`, `0x6459B6`, `0x645C73`, `0x645EEC` (fn `0x64541C`) and `0x6649F7`, `0x66501F`, `0x66525B`, `0x665F9A`, `0x66639F`, `0x6665FF` (fn `0x664610`), and `mov ecx,[0x213F3D8]` at `0x549F7B` (fn `0x549E40`), `0x54A524` (fn `0x54A410`): the `edx` ones look like stores to `+0x208` further on; the `ecx` ones call a method on the font. Second object `0x1E78684` (loaded at `0x673092`): 2 argument, 2 write, `mov ecx` at `0x6085D1` (fn `0x608550`).
- **hbut** `0x213ACF4`: 19 reads: 13 store, 2 argument, 2 write, other at `0x554CD3` (fn `0x554C90`) and `0x67F352` (fn `0x67F2F0`). `0x213F3DC`: 1 store, 2 argument, 1 write.
- **mgrn** `0x213ACF0` / **mred** `0x213ACF8`: 5 reads each: 1 store, 2 write, other in the same two functions `0x554C90` and `0x67F2F0` (which read all three of hbut/mgrn/mred: probably reload or spacing for the cursor-tooltip fonts).

Nothing new is needed for these beyond the 16xy method (copy per site, imm32 redirect); `fp_site` becomes a table over any font global.

## 2026-11-24: per-place fonts, step 1 done: magc, hbut, mgrn, mred sites (92 places)

**Classification of the remaining reads (static, both exes):**
- magc: the 10 `mov edx,[0x213F3D8]` in `0x64541C` / `0x664610` are stores: `imul eax,eax,0x94; … mov ecx,[eax+0x35767E4]; mov [ecx+0x208],edx; call 0x411634` (the panel table, 5 instructions on: the first scan looked at 3). Two reads **measure** a list with the font itself: `0x549F7B` (fn `0x549E40`, called from `0x5EDBD4`: reads the font's spacing `+0x2C`) and `0x54A524` (fn `0x54A410`, reached by pointer: `call 0x691810` on the font), both looping to `[0x213F448]`. They must use the same copy as the place they measure for.
- Every argument site passes the font to a text-object initializer (`0x6899F0`, or `0x691C00` for `0x635CB8` / `0x6360AC`), including those inside the loaders (`0x6800EF`, `0x68017B` in `0x67F950`; `0x67F3CB` in `0x67F2F0`; `0x67324E` in `0x672FE0`), which create text right after loading.
- **Not redirected** (they must see the original): the loads/writes of the globals, and the font lifetime code: delete-and-null in `0x554C90` (hbut, mgrn, mred: `call 0x692180` with 1) and `0x608550` (magc2), the existence checks in the loader `0x67F2F0`.

**Site table (`font_places.inc`, 92 entries):** 16xy 38 (unchanged), magc 32 (25 store, 5 argument, 2 measuring), magc2 `0x1E78684` 2 (argument), hbut `0x213ACF4` 15 (13 store, 2 argument), hbut2 `0x213F3DC` 3 (1 store, 2 argument), mgrn 1, mred 1 (stores in `0x555140`). Opcode check generalised to `8B /r` with mod 00 rm 101 (`8B 05/0D/15/…`) and `A1`. Each font's copies are made when that font loads (any global), so the redirects of each font go in at its first load. The own-metrics conversion of hbut keeps its state per font, not per object, so the hbut copies reuse the same new cells. Memory: 92 copies, about 11 MB (VirtualAlloc, kept for the process); font registry raised to 256.

**Measuring sites:** given their own copy for now (all copies are at the font's size, so nothing can mismatch); before sizes differ, each is grouped with the place it measures for (from the session).

**Tests:** replay font-places test: 92 sites' bytes in both exes by kind (store to `+0x208`, argument push of any register, measuring use), sites of unknown globals rejected; copies made for the 16xy sites only in the offline font test; mutation (a wrong magc address) caught. Replay ALL PASSED, build without warnings. Deployed `a8793d49…` (both copies). Next: step 2, the per-place size mechanism.

## 2026-11-26: per-place fonts: first sessions with all 92 places (pids 26656, 17356, 8080, 25552; Stock 12648)

**Sessions (build `a8793d49…`, deployed 2026-11-24; ini: TextHook, FontPages, FontRedraw=phil,hbut, FontPlaces=1, HudLayout=right; Journal 250, Tooltip 300, Name 300, the rest 200):** in all four, `92 in all, 0 skipped`: every place reads its own copy from the first load of its font, no crash, clean unload. Pid 12648 ran with `Stock=1` (no copies, 256² font page dumps). No F11 in these sessions.

**New places that drew text** (`place:` lines; 16xy as before):

| Site | Font | Strings |
|---|---|---|
| `6649F7`, `6665FF`, `66639F`, `66501F`, `66525B` | magc | main menu: New Game, Load Game, Options, Credits, Quit (one place per button) |
| `665F9A` | magc | main menu copyright line |
| `64575F`, `6459B6`, `645C73`, `645EEC` | magc | save list: save name ("at the inn", "first save"), "Level", the level number, the date |
| `66EADB`, `66EC3B`, `6704BB` | magc | single numbers ("5", "20", "6"), screen not identified |
| `5567BE` | hbut | HUD and world cursor tooltips (Compass, Combo screen, Inventory screen, Hit Points 100/100, Cut Low…) |
| `556950` | hbut | item names under the cursor (Bread, Fish, Knife, Mug of Ale) |
| `43BB1F` | hbut | "Character screen", "Journal" |
| `42C23E`, `42F01E` | hbut | character/equipment labels: Armour Value, Gold, Held Weapon, Ring, Back; Hit Points, Mana Points |
| `556C6D` | mgrn | names of characters under the cursor (Innkeeper, Shopkeeper, Stranger, Traveller) |

Still on their own (non-shared) objects, as expected: hbut `6721CF` (place names "The Eastern River", "Madrigal Inn"), phil `66B48F` (journal), 16xb `67FC49` (selected column label "Cut Low"; 16xb has no sites yet, so a separate HUD-label size would not cover the selected label). Not reached: a conversation, the quit dialog, mred messages.

## 2026-11-26: per-place fonts, step 2: a size per place (built)

**What (`[PlaceTextScale]`, with TextHook=1 and FontPlaces=1):** every place has a size, `g_fpPct[i]` in `font_places.inc` (percent, 50–600; 0 / missing = the size of its font's kind, e.g. InterfaceTextScale for 16xy). The ini key is the site address as the log names the place: `4471BB=150` for `copy@4471BB`. Names by place (step 4) come after the naming session.
- `font_places.inc` (plain C, shared with the harness): `fp_pct(i, kind)` (the size a copy gets), `fp_set_pct(site, pct)` (by address; clamps; refuses an address that is not a place), `fp_max_pct()`, `fp_tip_pct(tipKind)` (largest of TooltipTextScale and the places that draw cursor tooltips and their text in `0x555140`: hbut `5567BE`/`556950`/`556B33`/`556C88`, mgrn `556C6D`, mred `556BAA`).
- `soulbringer_modern.c`: `fp_config()` reads `[PlaceTextScale]` at load (only with FontPlaces and TextHook; Stock=1 turns FontPlaces off first); `tx_do_font_at(font, where, place)` scales a copy at `fp_pct(place, kind)` when it is made and on every reload (the copy is rebuilt from the unscaled original first, so it is scaled once); the log line says `at N% (place size)` when the size is the place's own. The font page scale k takes the largest place size into account; the tooltip box rules (`g_gts`) use `fp_tip_pct`; the text hook installs if only a place size differs from 100%. Startup log: the sizes set (`font places: N place size(s) set …`), and a note if menu-font places are sized but the two measuring places (`549F7B`, `54A524`) are not (they measure a magc list with the font itself and must match the place that draws it; that list is not identified yet).
- Nothing changes without `[PlaceTextScale]` entries: every copy is at its kind's size, as in `a8793d49`.

**Why it is consistent:** a place's measuring, wrapping, box sizing and drawing all read the one font pointer in its text object (`+0x208`), which is the copy; the texel fix maps any quad size to the glyph's rectangle, and the spacing setter follows each copy's registered size, so a copy at its own size needs nothing else.

**Tests:** new replay test "place sizes" (harness `J`): 16xY at 200% with `4471BB=150`, `66B65E=300`, `41E939=200`, `68A418=20` (→ 50), `443D38=900` (→ 600), `64EF68=0`, `5567BE=350` and an unknown address (refused); every 16xy copy at its place's size, the rest at 200%, the original at 200%; widths 20/26/39 px at 150/200/300% (raw 13), line heights 23/30/45, spacing −2/−2/−3; same after a reload; page-scale size 600, tooltip-rules size 350; mutation (copies at the kind's size) caught. Replay **ALL PASSED** (209 checks), `test_font_pages selftest` PASSED, build without warnings, imports unchanged.

**Build:** `701a3b62…` (SHA-1; Ubuntu clang 18.1.3). lld-link writes the build time into the PE header (one byte apart between two builds of the same source), so every build has a new hash: a hash names a file, not a source state.

**Next (step 3):** one session with every screen (checklist in `tests/README.md`), first sizes tried for known places; then step 4, settings named by place.

## 2026-11-26: HUD column highlighted labels: 16xb and 16xx places (98 places)

**Why (user):** the selected move label in the HUD column ("Cut Low") is drawn in 16xB, not 16xY, so it had no place: a separate HUD-label size would have resized only the unselected labels.

**Static scan (both exes, byte-identical):** 12 references to `16xb` (`0x213F3E0`) and `16xx` (`0x213F3E4`):
- **6 stores to a text object's `+0x208`** (the same pattern as the other places):
  - `0x41E910` (HUD column labels): loop 1 over 5 slots (`[0x357DC10]+i`): the selected move (`i == [0x6B80E4]`) gets 16xb at **`41E960`**; state 1 (`[0x365B0C2 + i*0x208] == 1`) gets 16xx at **`41EA06`**; otherwise 16xy (`41E939`). Loop 2 (`[0x357DC14]+i`): selected → 16xb at **`41E9A8`**, else 16xy (`41E9D0`).
  - `0x424758` (sets a menu-table text's font by state: 0 → 16xy `424765`, 1 → 16xx at **`42478B`**, 3 → 16xb at **`4247B1`**); called 10 times from `0x63E3A7`–`0x63E672`, a screen not seen in a session yet.
  - `0x63E88C`: 16xb for entries of the shared text-object pool (`[0x1E4AF6C + 4i]`) at **`63F1E2`** (same unseen screen).
- **6 loader reads** in `0x67F950` (`67FC38`, `67FCDD`, `6803C0`, `6803EC`: `mov ecx,[global]; call 0x681ED0`, the load into the font object; plus the two writes `67FC12`, `67FCB7`): not redirected (the load must fill the original, whose copies are then refreshed).

**Change (build `5c61e9be…`):** the 6 stores added to `fp_site` (98 places). 16xb/16xx are Interface fonts, so their places fall back to `InterfaceTextScale` like 16xy's. Nothing else changes: copies are made when 16xb/16xx load (`0x67F950`, right after 16xy), refreshed on reload, scaled per place.

**Tests:** replay font-places test now knows the two globals and checks all 98 sites' bytes in both exes (mutation: `41E961` instead of `41E960` fails in both exes); replay **ALL PASSED** (209 checks).

**Expected in the log** (FontPlaces=1, Log=1): `16xB.fnt … copied for 4 place(s)`, `16xX.fnt … copied for 2 place(s)`, `98 in all, 0 skipped`; the selected label as `place: 16xB.fnt copy@41E960 "Cut Low"` instead of `16xb.fnt obj … by 67FC49`.

## 2026-11-26: text sizes by screen: named settings replace the address list (phase 5b step 4, first part)

**User:** the `[PlaceTextScale]` list (98 addresses) is far too complex and not intuitive; asked for a simpler way. Agreed: one named setting per screen or area in `[UI]`, the addresses hidden in the DLL; and before that, the HUD column's highlighted labels (16xb/16xx, entry above) and the own-object fonts.

**Own-object fonts, sized by load site:** some text has a font object of its own instead of a copy of a shared one, so it has no site to redirect. Place names: hbut loaded at `6721CF` into the object at global `0x1E4EF84`, made in `0x6720E0`; the only reads are the two place-name texts (`0x672226`, `0x6727D6`, font as an argument) and the delete at `0x61746D`. So scaling that object where it is loaded sizes place names and nothing else. `fp_load[]` (font_places.inc) lists such load sites; `tx_after_load` scales the original at `fp_load_pct(site, kind)`. (Journal phil is alone in its kind, so JournalTextScale already covers it; the second magc/mgrn/mred objects are not identified yet.)

**Named groups (`fp_group[]`, font_places.inc):** 10 settings in `[UI]`, each a list of places (sites or load sites) identified in sessions:

| Setting | Places | Falls back to |
|---|---|---|
| MainMenuTextScale | 6649F7 6665FF 66639F 66501F 66525B 665F9A | Menu |
| SaveListTextScale | 64575F 6459B6 645C73 645EEC | Menu |
| OptionsTextScale | 4471BB 64EF68 | Interface |
| CharacterTextScale | 66B65E 66B4DD 660176 670A16 (shared pool: stats, Encumbrance, stack counts) | Interface |
| MapTextScale | 443D38 67B4E9 4291A8 670798 | Interface |
| HudLabelTextScale | 41E939 41E9D0 68A418 41E960 41E9A8 41EA06 | Interface |
| LabelTextScale | 42C23E 42F01E 43BB1F | Tooltip |
| PlaceNameTextScale | load site 6721CF | Tooltip |
| NpcNameTextScale | 556C6D | Name |
| MessageTextScale | 556BAA | Name |

0 / missing = the places follow their kind (as before); places in no group follow their kind too (conversations, quit dialog, cursor tooltips, the unseen screens).

**DLL (`soulbringer_modern.c`):** `fp_config` reads the group keys from `[UI]`, then `[PlaceTextScale]` (kept as a developer override by address, applied after the groups, no longer in the shipped ini). Any size set turns the font copies on by itself (`g_cfgFontPlaces = 2`; `[Debug] FontPlaces=1` is now only for copies without sizes plus the `place:` log). Log: `text sizes by place: OptionsTextScale=150 …`, overrides listed separately; the copies' `at N% (place size)` lines as before. The font page scale and the tooltip rules see group sizes like any place size.

**Ini (shipped and the test copy):** the address section removed; after the per-kind sizes, a "Text size per screen or area" block: the 10 settings at 0, each with a one-line description and its fallback kind in brackets; the FontPlaces comment says it is for developers. The test ini keeps all its values (Journal 250, Tooltip 300, Name 300, the rest 200, HudLayout=right, FontPlaces=1).

**Tests:** new replay test "place groups" (harness `I`): the table (32 places in 10 groups, every place known, none in two groups, keys unique and not per-kind keys, each key in the shipped ini as `<Key>=0`, no address list there); HudLabel 250 / Options 150 / PlaceName 300 / Message 0 / an unknown key: each group's places at its size, every other place 0 (= kind), the override `4471BB=175` beats OptionsTextScale, place names by load site; largest size 300; tooltip rules follow NpcNameTextScale=320; mutation (no group lines) caught. Replay **ALL PASSED** (210). Build `81046ece…`.

**Next:** step 3, the naming session with first per-screen sizes (checklist in tests/README), then ConversationTextScale and the quit dialog.

## 2026-11-26: enlarged labels broken onto two lines: the auto-fit's own width sum (fix built)

**User (screenshots, session 20980, Interface 200%):** in the options menu the text "overlaps" and breaks into lines although the panel has plenty of room ("TOOL / TIPS", "TEXT / DELAY", "ALWAYS / RUN", "SOUND / FX"); the same on the stats page ("HIT / POINTS", "NEXT / EXPERIENCE") and the HUD column. In the stock game (1024×768, session 11940) these are one line.

**Logged (build `8298a08b`, `textobj` lines: the text object's layout fields for every new string; sessions 23992, 5488):** every such label has sizing mode `+0x58` = 2 with target width `+0x5C` = 3840, clip rect = the whole screen (set by the screen code after the auto-fit, e.g. `0x4471EB`), and an auto-fitted box: "Tool Tips" 75×64 (two lines), "Sound FX" 91×64, HUD "Cut Low" 55×64, stats "Hit Points" 91×64. So no fixed width limits them: the auto-fit chose two lines.

**The auto-fit `0x411634` (static):** it measures the whole text itself (`[ebp-0x1C]`, full one-line width) and the longest word (`[ebp-0x54]`), then lays the text out with `0x413A64` (thiscall(text, width, int* outW) → height, ret 8) at `+0x1C8` (6) trial widths from the longest word to the full width (capped to the clip width), and picks one: mode 1 the width/height ratio closest to `+0x50`; mode 2 (`0x4137E0`) the width closest to `+0x5C`; mode 3 fixed width. Then box = the pick, `0x621774(text)` (offset for the alignment/anchor `+0x70`), `0x585050(text)`. In mode 2 with a 3840 target the widest trial (one line) should win; it does at 100%. With enlarged fonts the auto-fit's own sum comes out narrower than what `0x413A64` needs for one line (the scaled metrics are summed differently by the two), so the "full width" trial wraps too, and every trial is two lines.

**Fix (build `73ab083c`, with TextHook):** `0x411634` entry (`55 8B EC 81 EC A0 00 00 00`, 9 bytes, checked in both exes, restored on unload) jumps to `tx_fit_thunk`: the original runs, then `tx_after_fit(text)`: for sizing mode 2 and a font this DLL enlarged (registered at ≠ 100%), lay the text out with the game's own `0x413A64` at the target width (at most the clip width); if that is one line (height ≤ one line step = font `+0x18` + `+0x20` + text `+0x1DC`) and lower than the game's box, the box becomes (0, 0, layout width, one line) and `0x621774` / `0x585050` run as after the game's own pick. Since the width comes from the game's layout, drawing (same word measure) keeps it on one line. Fonts at 100%, modes 1 and 3 (tooltips are mode 1, target 200), narrow targets and text that cannot be one line are left alone. Log: `autofit: text … "Tool Tips" (16xY.fnt at 200%) box 75x64 -> 84x32 (one line)`. The decision is `tx_autofit_choice` in `text_scale.inc` (plain C).

**Where it applies (from the logs, all mode 2, target 3840):** options menu, stats page labels and values, HUD column labels (incl. the selected one), main menu, save list, inventory numbers, the quit dialog. 

**Also found in these sessions:** the **quit dialog** places: magc `6549BF` ("Quit the game?"), `654D5D` (Yes), `6550E3` (No), and a second copy `66569A` / `665A36` / `665DBA` (from the main menu). The save-list date is cut with "..." inside a one-line box (199×40): a different mechanism, not this fix.

**Tests:** new replay test "auto-fit fix" (harness `E`, a greedy word-wrap stand-in for `0x413A64`): "Tool Tips" 75×64 → 84×32, "Sound FX" → one line; unchanged at 100%, in mode 1, with a narrow target, for text wider than its clip, for a box already one line; mutation (one-line guard off) caught. Replay **ALL PASSED** (211).

## 2026-11-26: interface font redrawn in layers from Montserrat ExtraBold (`[UI] InterfaceFont`, built)

**User:** the interface font (options menu, combo screen, stats page, Encumbrance and "14/200") stays ugly at any size; asked whether upscaling it would help, then picked a redraw.

**Why not upscale (offline previews, `~/fontprev`):** EPX 4x and a per-colour smoothing of the original glyphs were barely better than today: the letters are 8×9-texel tiles with two rings, the letter body about 5 texels tall, so there is no detail to recover ("4" stays mangled). Redraws from TrueType faces (Montserrat ExtraBold, Fira Sans Bold, Bitter Bold, Cardo Bold) in the game's colours were clearly legible; **user picked Montserrat ExtraBold**.

**How the pixel fonts are built (from the page dumps, ring analysis):** 16xY: yellow strokes (F4E000), 1 texel wide, in a red/orange glow (FC2C2C, F09010) that fills the counters, a magenta ring (94205C/AC2C68), a dark border (1C0000). 16xB: light purple strokes (6060AC) in dark purple. 16xX: the letter is cut out (transparent) in a dark grey ring. All three keep their 202 records (lowercase codes have their own rectangles holding capitals).

**Design:** redraw into the **original rectangles** (no own metrics): the game's layout, advances and spacing stay exactly as they are; only the letters change. `font_pages.inc`:
- `fpg_ui_colours()`: per font, rings of the original A–Z texels (0 = touches transparency, 1 = touches ring 0, 2 = core); outer = darkest of ring 0's three most frequent, line = the brighter of ring 1's top non-core colours, face/shade = the two most frequent core colours (brighter on top), cut-out = more enclosed transparent texels than core texels. Results: 16xY F4E000 / FC2C2C / 94205C / 1C0000; 16xB 6060AC / 58549C / 44145C / 04040C; 16xX cut out, 2C2C2C / 0C0C0C.
- `fpg_glyph_layers()`: outer ring (outerPx), line ring (linePx), the letter in the shade colour, the face over it where the letter also covers the texel shadePx below (a band of shade along the bottom of every stroke); cut-out fonts clear the letter from the rings. Condensed if letter + rings is wider than the rectangle; nothing written outside it.
- `fpg_ui_em()`: em size with 'H' as tall as the original 'H' rectangle minus the rings at both ends; `fpg_ui_code()`: lowercase (a–z, Latin-1) drawn as capitals.

**DLL (`font_hd.inc`, `soulbringer_modern.c`):** `[UI] InterfaceFont=1` turns FontPages on (and page scale ≥ 4 unless FontPageScale is set); after each upload of 0x4E–0x51 the slot's 16xY/16xB/16xX glyphs are redrawn with GDI from `SoulbringerModern\fonts\Montserrat-ExtraBold.ttf` (FR_PRIVATE; face "Montserrat ExtraBold", weight 800; fallbacks Arial Black, Segoe UI Black, Tahoma; `[Debug] InterfaceFontFace/Weight/File`), rings and shade (k+1)/2 px each (2 at k = 4). The colours come from the letters on page 0x50, so the redraw waits until all four pages were uploaded once (or 600 renderer calls); colours are kept per font. Independent of FontRedraw (journal/tooltips). Stock=1 turns it off. Log: `interface font: letters at N px em …`, the colours, `interface font: slot XX: N glyphs redrawn`.

**Font file:** a static instance of Montserrat[wght] at wght 800 (fontTools instancer, names updated: family "Montserrat ExtraBold"), `dist/fonts/Montserrat-ExtraBold.ttf` + `Montserrat-OFL.txt` (SIL OFL 1.1, no Reserved Font Name), packed by `make_release.sh`.

**Tests:** `test_font_pages selftest` gained layer checks (face on top, shade band at the bottom, line and outer rings, nothing outside the rectangle, cut-out transparent, no-ink → untouched, lowercase → capitals); new mode `test_font_pages ui` (via `tools/ui_font_preview.py`, FreeType glyphs at the em the DLL picks) on the real pages: colours as above, 570 glyphs drawn, all with ink, no texel outside the three fonts' rectangles changed — UI PASSED. Replay ALL PASSED (211). Build `8a8da356`. Shipped ini: `InterfaceFont=0` until checked in game; test ini: 1.

## 2026-11-26: menu font magc redrawn into its own cells (`[UI] MenuFont`, built)

**User:** after comparing uncial faces (Uncial Antiqua, MedievalSharp, Morris Roman, Eagle Lake), Eagle Lake is the top contender ("closest to the original"); MedievalSharp as a secondary option, switchable in the ini. Morris Roman's licence (1001fonts EULA, sections 3–4) allows private use but not publishing or distributing it, so it is not bundled; `MenuFont=Custom` lets a private build use it.

**magc, as the files and page dumps show it (reverse engineering, offline):** `data\magc.fnt` has 192 records, 191 drawn (codes 33 and up, Latin-1 included) plus the space (no page, advance 4 texels). The glyphs are spread over three pages: 24 on 0x4E, 116 on 0x4F, 51 on 0x50 (none on 0x51). Line height 19 texels; 'H' 11×10 at y offset 4 (so the baseline is 14 texels below the line top), 'x' 8 high at y offset 8, 'g' 11 high at y offset 8 (descenders 5 texels). The letters have no outline: yellow strokes (228,228,40, 41% of the drawn texels) shading through olive (152,136,40), brown (128,96,24; 104,60,12) to dark brown (64,32,4; 36,24,8) at the stroke edges, i.e. anti-aliasing baked into the palette indices. In the exe the font object is `0x213F3D8` with a second object `0x1E78684` (TEXT_SCALING_PLAN section on per-place fonts); td_file index 10.

**Why own cells (not the original rectangles):** magc has ascenders and descenders (line 19, 'H' 11×10, x-height 8), and an uncial face's letters differ in width from the original's; squeezed into the old rectangles they would be condensed. Same treatment as phil/hbut (step 5).

**DLL:** own metrics generalised from 2 to 3 fonts (`FPG_OWN_N`; td_file 8 phil, 9 hbut, 10 magc), each with its own face: Cardo for phil/hbut (`FontRedraw=phil,hbut`, as before, the two together), the menu face for magc (`[UI] MenuFont`: EagleLake 400 / MedievalSharp 500 / Custom from `[Debug] MenuFontFace/File/Weight`; no stand-in face: if GDI cannot give it, magc keeps its letters). `g_fpgOwn` is a bit mask; fonts not converted keep their rectangles occupied, the cells of all converted fonts are packed together; the redraw first clears every moved glyph's old rectangle, then draws each font from its own face. Colours per font from the first uploaded page that holds its letters (magc lies on 4E/4F/50: bright yellow fill, darkest brown edge of k/2 px at alpha 200); when a converted font gets its colours, all pages seen so far are redrawn; with MenuFont the redraw waits until all four pages were uploaded (as the interface font does). MenuFont needs the text hook (else logged and off), turns FontPages on and page scale ≥ 4.

**Offline (k = 4, PIL metrics):** Eagle Lake em 52 px (baseline 13), MedievalSharp em 53 px (baseline 14), line 19 kept, 190 cells each; with phil/hbut (Cardo) 570 of 570 cells packed. Eagle Lake comes out larger than the original letters (its x-height is high for its cap height) and its "Q" tail (72 px ink on a 48 px advance) widens the Q cell, which leaves a visible gap in "Quit"; to judge in game (MainMenuTextScale can make the menu smaller).

**Files:** `dist/fonts/EagleLake-Regular.ttf`, `MedievalSharp-Regular.ttf` (unmodified) + OFL texts with each font's copyright line; `make_release.sh` ships them. Shipped ini: `MenuFont=EagleLake` (active only with TextHook=1).

**Build:** `cdbc346c`.

**Tests:** `test_font_pages layout` reads "SBM3" metrics (any of phil/hbut/magc); `tools/menu_font_preview.py`; replay test "menu font".

**Open (to check in game):** menu size with Eagle Lake (larger than the original letters at the same cap height); the Q gap in "Quit"; that conversations (also magc) still look right; the save-list date and the copyright line.

### Eagle Lake with lining figures ("Soulbringer Uncial", build `48ec9c47`)

**User:** Eagle Lake's digits are offset ("I cannot unsee it"); can the font be changed? Eagle Lake has only old-style figures (3 5 7 9 hang to -520 units, 1 is x-height 1180; 0 2 4 6 8 run about -17..1568, units per em 2048) and no `lnum` alternates (GSUB: aalt, frac, liga, ordn, sups). The OFL allows modified versions, but "Eagle Lake" is a Reserved Font Name, so the result is renamed.

**`tools/make_menu_font.py`** (fontTools): 3 5 7 9 moved up and fitted to the 0/2/4/6/8 span (-17..1568), 1 stretched upwards from the baseline to 1568; the digits are simple glyphs without instructions and no composite uses them, so nothing else moves. Names: family "Soulbringer Uncial", PostScript `SoulbringerUncial-Regular`, description (name 10) says what changed. `SoulbringerUncial-OFL.txt` keeps the Eagle Lake copyright line plus a modification note. `MenuFont=EagleLake` now loads this font; `EagleLake-Regular.ttf` stays in `dist/fonts` as the source, not shipped. Replay test "menu font" checks the family name and that all ten digits are lining.

### Docs pass (2026-11-26, evening)

All docs brought up to date with the menu font: HD_FONTS_PLAN (status, section 2 item 7 "magc", design, step 5), TEXT_SCALING_PLAN (phase 7 no longer says "magc enlarged only"), CLAUDE.md (agreed order), ROADMAP. Correction: earlier notes in this entry and a code comment said magc lies on pages 4F/50; it lies on 4E (24 glyphs), 4F (116) and 50 (51). Only comments changed in `font_hd.inc` (the colours always came from the first page holding magc letters), so build `48ec9c47` in the game folder is the same code.

## 2026-11-26 (night): copyright line and save-list date with enlarged text (build `93bd4461`)

**User (session pid 24680, Eagle Lake menu font on, Menu 200%):** "It looks pretty good." Two things to fix: the copyright line at the bottom of the main menu is not at its original place (reference screenshot `Reference main menu.bmp`, 1024×768), and the save list cuts the date and time with "..." ("07/16/26 21:2...", "11/20/26 17:1...") although the panel has plenty of room.

**Copyright, reverse engineering** (main-menu builder around `0x665D00`–`0x666180`, place `665F9A`):
- `0x665E14`: the line is created by `0x62C45C(ecx = text, eax = x, edx = y, arg4 = width limit)` with x = W·512/768, y = H·480/512, limit = W·500/768 (W = `[0x367370C]`, H = `[0x3673708]`: the game's screen width and height, 3840 × 2160 here).
- `0x665F9A`: font set to magc (`0x213F3D8`, our place copy), auto-fit `0x411634`, mode `+0x70` = 6, auto-fit again.
- `0x665FF2`: `0x549FC4(text, &rect)` reads the text rectangle into `[ebp-0x49C]` (left, top, right, bottom); then **x = W − w·W/768, y = H·510/512 − h·H/512** (constants `0x36A3D38` = 1/768, `0x36A3D40` = 768, `0x36A3D48` = 1/512, `0x36A3D50` = 510), stored at `0x666143` (`+0x64`) and `0x66614F` (`+0x60`).
- At 1024×768 that is x = 1024 − 1.33·w: with the original w ≈ 365 the line ends at x ≈ 900, as in the reference (ink 536..897 × 739..753). At 3840 wide the factor is 5: w 720 (original letters at 200%, session 16048) gave x = 240, w 774 (Eagle Lake, session 24680) gave x = −30, drawn at the left edge of the 4:3 area. So the formula only works at 1024×768; the larger the text and the screen, the further left.

**Fix:** a jump at `0x666143` (15 bytes, original bytes checked, restored on unload) to `tx_copy_thunk`: x = W·897/1024 − w, y = H·756/768 − h (`tx_copyright_xy`, text_scale.inc): the right edge and bottom where the 1024×768 game has them (rectangle bottom = ink bottom + 3). 4K, w 774: x = 2589 (right edge 0.876 W, as the reference); 1024×768, w 365: x = 532 (game: 537). Installed with the text hook.

**Date, reverse engineering** (save list, places `64575F` name, `6459B6` "Level", `645C73` level, `645EEC` date):
- `0x645DC5`–`0x645DEA`: the date/time string is formatted (`0x6AA69B`, 32 chars), widened to UTF-16.
- `0x645ED4`: `mov dword [esp+0xC], 200`, then `0x62C45C` (`0x645EE2`): its arg 4 goes to `0x621E44(text, string, limit, 1)`, which stores the limit at text `+0x1E0` and, measuring '.' (`0x413894`/`0x6245C4`) with the text object's font **at that moment** (the default 16xy, before `0x645EEC` sets the magc place copy), cuts the string with "..." when it is wider than the limit.
- The limit is a fixed 200 screen pixels at every resolution; at 4K with 16xy at 200% "07/16/26 21:25" is wider, so it is cut (the log's auto-fit lines show "07/16/26 21:2..." in 16xy before the font changes).
- Other callers of `0x62C45C`: `0x645755` (save name, computed limit), `0x665F90` (copyright, W·500/768), `0x668397`; 21 calls to `0x62C45C`/`0x621E44` in all.

**Fix:** the immediate at `0x645ED8` becomes 200 × (largest text size in use)/100 (`tx_date_limit`; 400 at 200%), checked (`C7 44 24 0C`) and restored on unload; with the text hook.

**Tests:** harness `M <W> <H> <w> <h> <maxPct>`; replay "menu places" (both sessions' numbers, 1024×768, clamping, right edge at 0.876 W). ALL PASSED.

## 2026-11-26 (night): conversation screen: portrait, dialogue box, flicker (build `3a1e36f0`)

**User (session pid 20048, 4 screenshots in the Madrigal Inn: Chant, the innkeeper):** the NPC portrait frame is still stretched, maybe the dialogue boxes too: check that boxes and text are not stretched. Also look at the earlier bug: the portrait flickers for a moment when the dialogue moves to its next set of text.

**What the game draws** (frame capture 12, 4K, a conversation frame; canvas 640×480 in brackets):
- Letterbox bands: `0x4B686A`, material `0x4D`, full width, y 0–270 and 1890–2160 [0–60, 420–480], in their own flush (RenderAllBuffers `0x5EF21A`/`0x5EF247`).
- Dialogue box: `0x456ABD` (the tooltip/box routine), material `0x4D`, 2118–2803 × 296–524 [353.0–467.2, 65.8–116.4]: sized around the text in screen pixels, right edge at canvas 467.2.
- Text: `0x42B0BC` glyph batches (magc), right-aligned inside the box, glyphs in screen pixels.
- Portrait with its gold frame: one sprite, `0x4A9195`, material per NPC (`0x6F` Chant, `0x6D` the innkeeper; `0x6E` in the 2026-11-21 notes), 2823–3687 × 86–734 [470.5–614.5, 19.1–163.1]: 144 × 144 canvas units, so square at 640×480 and **stretched to 864 × 648** (4:3 → 16:9) on a 16:9 screen; flushed at `0x5EFB36`.
- Choice list ("Local Talk", "Buy Food and Drink", "Leave"): boxes `0x456ABD` at x 1 (top left), text in screen pixels: not stretched.
- So only the portrait is stretched; box and text are placed by the canvas (their right edge follows the stretched width) but keep their pixel size.

**Fix (ui_layout.inc, with Layout on):** the conversation is recognised by the top letterbox band (this or the previous frame). The portrait (by its canvas rectangle, any material) is made square again (648 × 648) with its right edge where the HUD's right edge would be (`map_right`, 3725.25 at 4K; centred with HudLayout=center); the dialogue box (a fixed box with its right edge near canvas 467, in the top part) and its text move by the same amount (+259.25), keeping the 15 px gap.

**Flicker, found:** the 30 s window around the conversation (1850 frames) has 3627 commits from the sprite caller `0x4A9195` where portrait + cursor would give 3700: the game leaves the portrait out of ~73 frames, a few at each change of dialogue line (the hover log shows the text gone for 2 frames at the same moments, e.g. frames 7100–7102). The letterbox commits (`0x4B6B92`, 3700) are complete, so the bands stay. Not something the proxy caused (reported 2026-11-23, before any conversation work). **Mitigation built:** at EndFrame, a frame with the letterbox but no portrait gets the last portrait drawn again (`ui_draw_quad`: the saved 6 vertices, bucket, material and arg 4 through AddTri/CommitTri, as the aspect-cap bars are drawn), for up to 30 frames; forgotten when neither letterbox nor portrait is drawn. With `Log=1` the log names every gap ("conversation: the portrait was missing for N frame(s) ..."). To confirm in game whether this removes the flicker (if the game also skips the bands in those frames, it cannot trigger: the log will show).

**Tests:** harness `e` (EndFrame), `HQ` lines; replay "conversation" (positions, held portrait, no hold without letterbox, Layout=0 untouched). ALL PASSED.

### Portrait hold: provisional, and how to remove it (2026-11-26, later)

**User:** the flicker may be the original game's behaviour (to be checked against videos online); keep the fix easy to remove. Portraits are now presented properly (square, top right: confirmed in game).

**Session pid 1668 (log `conversation:` lines):** every change of dialogue line leaves the portrait out of exactly **1 frame** with the letterbox on screen (frames 2053, 3813, 4647, 4966, 7421), each filled by the held portrait. At the start of a conversation the letterbox is on for 240 / 417 frames before the first portrait (the camera moving in): nothing is held there (no portrait yet). (The first build's log line said "last portrait drawn instead" for those too: it counted holds over the whole session; now per gap.)

**Switch:** `[Debug] ConversationPortraitHold` (default 1; 0 = the game's own drawing, nothing else changes; in the shipped ini with a comment).

**How to remove it completely:** in `src/ui_layout.inc` delete the block starting "conversation portrait hold (PROVISIONAL" (globals `g_fPort`… `CONV_HOLD_FRAMES`), the `g_portV`/`g_portHave` saves inside the portrait branch of `ui_flush` (keep `g_fPort = 1` only if the log lines stay), and `ui_conv_end()`; in `src/soulbringer_modern.c` `g_cfgPortraitHold` and its ini read, `ui_draw_quad()` and its prototype, and the `if (idx == IDX_EndFrame) ui_conv_end();` call in `hook_pre`; in the harness the `ui_draw_quad` stub, `g_cfgPortraitHold` and the `e` command; in `replay.py` the held-portrait checks of `conversation_tests` (the `held` lists); the ini lines; CHANGELOG/ROADMAP mentions. The portrait's square layout does not depend on any of it.

## 2026-11-26 (late): name/message fonts mgrn/mred redrawn (`[UI] NameFont=Custom`)

**User:** next, the "unique green font" of named NPCs under the cursor (screenshots, session 1668: "Shopkeeper", "Chant"). It is **mgrn** (green), with **mred** (red) its twin: the same letters, another palette.

**The fonts (offline, `data\mgrn.fnt` / `mred.fnt` and the page dumps):** 192 records each, 191 drawn (mgrn: 46 on 0x4E, 79 on 0x4F, 66 on 0x50; mred: 23 / 78 / 90), space 4 texels, line 17, 'H' cap 9 texels at y offset 3 (baseline 12), x-height 6, descenders to 17. Strokes 1–2 texels, letters 4–6 wide (W 14). Shapes: A without a crossbar (Λ), G open with a spur dropping below the baseline and curling left, Q's tail below the line, M splayed, W as two Vs. No outline: each glyph mixes light and dark tones of its colour (mgrn (188,252,184) … (52,100,48) and greys (116,116,88), (60,60,60), (28,28,28); mred (252,40,0) … (32,0,0)). Where: names of characters under the cursor (mgrn, place 0x556C6D), pickup messages ("Found an item!", "Gained object: Knife", mgrn), "Locked." / "Empty." (mred, place 0x556BAA); objects 0x213ACF0 / 0x213ACF8 (+ loads at 0x674891/0x67F5DA mgrn, 0x674823/0x67F4D8 mred).

**Face:** the modern sans faces first proposed (Montserrat, Fira, Inter, Open Sans, DM Sans, Poppins) and a condensed list were rejected ("none come close"); the user asked to match the G and found **Procopius** (David F. Nalle, Scriptorium, 1993/1997): A without crossbar, descending G spur, the same flared calligraphic sans: very likely the original's face. Commercial (sold by Scriptorium/MyFonts), so **not bundled**: used privately through `[UI] NameFont=Custom` with `[Debug] NameFontFace=Procopius`, `NameFontFile=SoulbringerModern\fonts\Procopius_Regular.ttf` (both the shipped ini's Debug defaults; the shipped `NameFont=0`). Procopius has 169 glyphs: 114 of mgrn's 191 codes (no accented capitals etc.).

**DLL:** own metrics from 3 to 5 fonts (td_file 8–12: phil, hbut, magc, mgrn, mred); mgrn/mred share the name face and go together (like phil/hbut). New: a code the face does not have gets no new cell (`fr_met` checks `GetGlyphIndicesA` with GGI_MARK_NONEXISTING_GLYPHS, loaded optionally; before, GDI would have drawn its default character) and **keeps its original rectangle**, which stays occupied for the packing (before, a missing glyph's rectangle could have been packed over). Style as magc: the font's bright colour, darkest colour as a soft k/2 px edge. Cells array 768 → 1024 (fpg_pack's limit). The redraw waits for all four pages when any font beyond phil/hbut is converted.

**Build:** `72240fa6`.

**Offline (k = 4):** with Procopius, mgrn/mred em 49 px (baseline 12, line 17), 114 cells each, 77 glyphs keep their rectangles; all five fonts: 798 of 798 cells packed, LAYOUT CHECKS PASSED. Replay "menu font" now packs all five (MedievalSharp standing in for the name face: 950 of 950).

### Name font face: the user's `mgrn-regular.ttf` instead of Procopius (build `05dd9635`)

**User:** replace Procopius with an attached font, `mgrn-regular.ttf`. Its name table: family "mgrn", Regular, "Version 0.1", weight class 300, no copyright or licence entries, 217 glyphs / 195 characters (fontTools): the same Procopius-style letters (crossbar-less A, descending G spur), a little lighter and with more characters. Of the 191 drawn mgrn codes only 19 are not in its cmap (soft hyphen, ¯ ° ± ² ³ µ ¹ ¼ ½ ¾ Ð × Ý Þ ð ÷ ý þ), against 45 for Procopius. Offline (k = 4): em 48 px, baseline 12, line 17, 190 cells per font; all five own-cells fonts 950 of 950 packed. Origin and licence unknown, so treated as private like Procopius: not in the repo. Defaults (code and the shipped ini's `[Debug]`) now `NameFontFace=mgrn`, `NameFontFile=SoulbringerModern\fonts\mgrn-regular.ttf`, `NameFontWeight=300` (its own weight, so GDI does not embolden or substitute); the user's ini the same. `Procopius_Regular.ttf` is still in the game's fonts folder (the proxy cannot delete files there) and no longer used.

### `mgrn-regular.ttf` bundled as the default name font (OFL) (build `88039b15`)

**User:** use a general licence so anyone can use it; it is "essentially an upscaled version of the in-game font"; mgrn-regular is the default replacing the game's mgrn. **Done:** `dist/fonts/mgrn-regular.ttf` with name-table entries added (copyright "Copyright (c) 2026, the Soulbringer Modern contributors.", description, licence (ID 13) and licence URL (ID 14): SIL Open Font License 1.1; nothing else changed) and `dist/fonts/mgrn-OFL.txt`; `make_release.sh` ships both. `[UI] NameFont`: `Mgrn` (1, the bundled face, family "mgrn", weight 300; the shipped default), `Custom` (2, `[Debug] NameFontFace/File/Weight`, now empty in the shipped ini), `0` (the game's). Replay "menu font": the shipped ini has `NameFont=Mgrn`, the release list has the font and its licence, and the five-font layout uses mgrn-regular.ttf (950 of 950 packed).

**Note for the record (told to the user):** its outlines are a new drawing (other point structures than Procopius: 'G' 72 points against 50), but its proportions follow Procopius closely (advance widths 2–3 % wider, glyph for glyph), as they would for an upscale of the game's font, which was itself drawn in Procopius. The licence decision is the user's.

## 2026-11-26 (late): the tooltip font hbut from mgrn-regular too (`[UI] TooltipFont`, build `acdb8c9d`)

**Finding (offline, all fonts compared pixel mask by mask):** the 16 `.fnt` files are 7 designs. **hbut = mgrn = mred**: all 191 glyphs have identical boxes and identical pixel masks, only the palette indices differ (hbut cream with darker shades). The five 5Px* fonts are one design in five colours; numg = numr (13 glyphs: digits, + - / : =, codes 43–61); 16xY/16xB/16xX share sizes but differ in their rings; phil (journal) looks like the same Procopius family (crossbar-less A, descending G) but its masks differ from hbut's (another weight or rendering); magc and cred (credits: line 35, cap 19, a large white serif; not seen in a session yet) are their own. Sheet: `all_game_fonts.png` (session files).

**User:** use the mgrn upscale for hbut. **Change:** `[UI] TooltipFont` = `Mgrn` (1: hbut from the bundled mgrn-regular, face "mgrn", weight 300), `Cardo` (2: as before), `0`/`Original` (3: the game's letters); missing/empty = `[Debug] FontRedraw` decides (as before). 1/2 set FontRedraw's hbut bit, 3 clears it; FontPages forced on (k ≥ 4). With TextHook: own cells (hbut alone is now wanted with `TooltipFont`, and the "phil and hbut go together" rule only applies without it); without TextHook: hbut redrawn inside its original rectangles, and that path now opens each font's own face (it used Cardo for both). Style unchanged for hbut: bright fill, dark edge (k+1)/2 px at alpha 220. Offline: phil (Cardo), hbut + mgrn + mred (mgrn-regular), magc: 950 of 950 cells packed. Shipped ini `TooltipFont=Mgrn`; replay "menu font" checks it and packs hbut from mgrn-regular.

## 2026-11-26 (late): the journal font phil from mgrn-regular too (`[UI] JournalFont`, build `8654a101`)

**phil vs hbut (offline):** the same typeface (Procopius-style: crossbar-less A, G with a descending spur, same K and y) drawn one pixel larger: cap 10 vs 9 texels, x-height 7 vs 6, y offsets one more; only 16 of 191 boxes are equal, lines ~2 % wider (1195 vs 1168 texels for all glyphs); ink colours (120,112,84), (148,132,104), (160,160,124) … for the parchment. **User:** replace Cardo with the mgrn upscale (the size difference is handled by the text sizes).

**Change:** `[UI] JournalFont` with the same values as `TooltipFont` (Mgrn 1 / Cardo 2 / 0 = original 3 / missing = FontRedraw decides) for phil; 1/2 set FontRedraw's phil bit, 3 clears it; phil alone is wanted for own cells; the "phil and hbut together" rule now only applies when neither setting is used. Style unchanged (phil: darkest colour as fill, no edge). Offline: phil em 54 px from mgrn-regular (hbut 48 px: the pixel of difference), baseline 14, line 17, 190 cells; all five fonts 950 of 950 packed. Shipped ini `JournalFont=Mgrn`, `TooltipFont=Mgrn`, `NameFont=Mgrn`: Cardo is only used when chosen. Replay "menu font" packs phil from mgrn-regular and checks the ini.

### Renamed: Soulbringer Text (build `433f9403`)

**User:** rename the face; "the more simplified the better"; the ini will get a user-friendliness pass later, this is a first step. **Done:** family "Soulbringer Text" (name IDs 1/4/16, PostScript `SoulbringerText-Regular`, unique ID, description), file `dist/fonts/SoulbringerText-Regular.ttf` + `SoulbringerText-OFL.txt` (the `mgrn-regular.ttf` / `mgrn-OFL.txt` in `dist/fonts` replaced; glyphs untouched). The three settings now sit in one ini block with plain values: `NameFont` / `TooltipFont` / `JournalFont` = `Text` (Soulbringer Text) | `Original` | `Cardo` (tooltips, journal) | `Custom` (names); parsed by `ini_font_choice` (case and spaces ignored; `Mgrn`, `SoulbringerText`, `1`, `0`, `Off` still accepted). Log lines name "Soulbringer Text". Replay "menu font" checks the new file names and `=Text`. In the user's folders the old `mgrn-regular.ttf` / `mgrn-OFL.txt` stay (the proxy cannot delete files) and are no longer used.

## 2026-11-27: conversation text: letter spacing fixed, `ConversationTextScale`

**Session 13012 (user screenshots, 15 BMPs):** dialogue text magc `copy@6800EF` (text object: mode +0x58=1, +0x5C=200, right edge 2784, 3-5 lines 40 px apart at 4K, menu size 200%); choice list magc `copy@68017B` at x=20, y=10/51/92 (mode 2, width 3840), top left inside the letterbox, the pentagram cursor beside the chosen line. Both made in the loader 0x67F950.

**RE:** 0x6899F0 (called for both texts) is a plain setter: rect args -> +0x0C..+0x18 and +0x3C..+0x48, font -> +0x208, [0x35565E8] -> +0x200, [0x35565E4] -> +0x204, byte [0x6B813C] (8) -> +0x1CC, byte [0x3556330] -> +0x1D0, then 0x411634. +0x1CC/+0x1D0 are the object's defaults from the constructor 0x455A.. (+0x1C8=6, +0x1CC=8; logged as "draw mode" 1D0=1); not letter spacing. 0x4556A0(2) follows for the dialogue.

**Cause of the loose spacing:** not the game: `fpg_glyph` condensed every letter by 2 x the outline (k/2 = 2 px each side at k = 4) when ink + outline was wider than the cell. Uncial letters fill their advance, so each lost ~1 texel unit: thinner letters, visible gaps ("r e f r e s h m e n t"), unlike the face rendered normally. Reproduced offline (cells from `menu_font_preview.py`, condensing simulated). **Fix:** `FpgStyle.edgeClip` (font_pages.inc), set for magc: the letter keeps its width, the outline is cut at the cell's sides. Affects the main menu and save list too (same font): letters slightly fuller. Selftest case added.

**`[UI] ConversationTextScale`:** new group in `fp_group` with `0x6800EF` and `0x68017B`; shipped ini `ConversationTextScale=0` (follows `MenuTextScale`); user's ini set to 300 for the check. Replay place-group test sets it to 280.

**Next:** user checks size, spacing, wrapping and the dialogue box next to the portrait at 300%; then the choice list placement (it is at the original spot, the top-left corner).

**Confirmed (user, 2026-11-27, build `612c2792`):** conversation text "looks much better", `ConversationTextScale=300` kept in the user's ini (the shipped default stays 0 = `MenuTextScale`). The choice list stays where the game puts it (top left) for now.

### Quit dialog: two copies, parked

**From the logs:** "Quit the game?" / "Yes" / "No" are drawn by two sets of magc places: `66569A` / `665A36` / `665DBA` after the main menu's Quit (session 13012, end of the log) and `6549BF` / `654D5D` / `6550E3` after the Quit button of the in-game options menu (Load / Save / Quit row, session 12400). The "Q" is drawn separately from the rest of the line (as in the main menu's "Quit"). Neither set is in a group, so both follow `MenuTextScale`, not `MainMenuTextScale` (they look tied to the main menu only because the user's `MainMenuTextScale` is 0). **Suggestion given:** add both sets to `MainMenuTextScale` instead of a new setting. **User:** document it and leave it for now.

### Credits parked; combat numbers looked at (session 15904)

**User:** the credits screen can wait (parked in ROADMAP). Numbers next: combat damage indicators.

**Session 15904 (7 screenshots, a fight with brigands outside Madrigal):** damage numbers are numr (`numr.fnt`, own object loaded by `67FE78`, "-1" … "-19"), a miss/zero in numg (`67FEF5`, "0"). Both loaded at `NumberTextScale` 250% (line 13 -> 33); a "-16" measures about 37 x 20 px at 4K. The look: chunky pixel digits, yellow fill with a red one-texel outline, each texel 2.5 screen pixels (blocky; screenshot 5). Also in this session: mred "You died!" / "Please click the left mouse button when ready." (`674823`), mgrn "Experience gained: x 3", "Gold gained: x 4", "Gained object: Knife" (`674891`), cred "GAMEO" / "VER" (`67FFEF`, game over).

## 2026-11-27: combat numbers redrawn (`[UI] NumberFont`, build `bae57729`)

**User:** compare original, upscaled and a heavy plain font (sheet `numbers_comparison.png`, character sheet `numbers_character_sheet.png` in the game folder: numr/numg have the same 13 shapes, `+ - 0-9 =`, 7x8 texels incl. a one-texel outline, '1' 6 wide, '4' 8 wide, '-' 7x3, '=' 7x5; numr yellow ECB018 / red C40000, numg green 80CC54 / dark green 0C3818). Free 8-bit-style options were listed (Pixelify Sans, Press Start 2P, Silkscreen, Bungee); **user chose Montserrat ExtraBold**, "no need to complicate things".

**Change:** `[UI] NumberFont` = `Montserrat` (1; also `Bold`, `1`) / `Original` (0). Drawn like the interface font into the original rectangles (layout and spacing unchanged), but as fill + outline (`fpg_glyph`, edge k px = one texel, alpha 255, condensed to leave room for it): font_pages.inc `fpg_num_em` ('8' = (h - 2) x k px tall, h = 8), `fpg_num_base` (baseline = the '8''s last fill row, line row 12; cell base = 12 - y offset), `fpg_num_colours` (the two most frequent colours of the digits, brighter = fill; `fpg_colours` splits at the median and gave red/red), `fpg_num_code` ('-' drawn as the en dash 0x96: Montserrat's hyphen is 13 px of the 20 available and left a gap before the digits). font_hd.inc `fpg_redraw_num` (face/file = the interface font's, `[Debug] InterfaceFontFace/File`), called per page from `fpg_redraw_page`; the page wait and the 4x pages include `g_cfgNumFont`. Shipped ini and the user's: `NumberFont=Montserrat`.

**Offline (k = 4):** em 33, baseline row 12, 26 glyphs drawn, 0 kept, 0 refused, nothing outside numr/numg changed (`tools/number_font_preview.py` -> `test_font_pages numbers`: NUMBERS PASSED); replay ALL PASSED (new "number font" test). Note: the game's '1' is narrower (6 texels) and the face's '1' is centred in it, so "16" keeps a small gap as in the original.

**Next:** user checks a fight (damage, a miss), with `NumberTextScale` as wanted.

## 2026-11-27: street-talk portrait squared (build `d3f7cab0`)

**User:** the upscaled text looks good (combat numbers included). Guards' portraits are still stretched.

**Session 28448 capture 11 (4K, a guard outside, "You'd best get indoors, stranger..."):** no letterbox (the HUD stays), so the conversation layout (`g_fConv`, letterbox bands) never applied. The portrait is the same 144 x 144 canvas sprite (0x4A9195, b=2, mat 6D) at canvas **363.8-507.8 x 32-176** (screen 2183-3047 x 144-792: 864 x 648, stretched, layout `-S`), drawn *after* the dialogue box (0x456ABD, canvas 200-360.5 x 74.2-133.8, right edge 3.3 units left of the portrait, text right-aligned in it). Same spot in session 15904. Survey of all logs for 144 x 144 sprites: letterbox portrait 470.5/19.1, street portrait 363.8/32.0, and a menu one at 79.2/79.6 (already pillarboxed, `MS`).

**Change (ui_layout.inc):** `ui_conv_portrait` returns 1 (letterbox) or 2 (street). `ui_flush` looks for a street portrait in the frame's batches first (it comes after the box) and remembers its geometry (`g_strA/B/H`, `g_strFrame`); street mode = one seen within `CONV_HOLD_FRAMES` (30, the game also skips it for a frame on a new line). The portrait is squared around its centre's 4:3 position (`map_center`): 4K 2117.25-2765.25; the box (right edge at canvas 355-366, above y 200, not at the cursor) and its text get the same shift as the portrait's left edge (-65.75), keeping the 20 px gap. Layout=0: untouched. Not held/redrawn (the 1-frame skip of the street portrait is left as the game does it).

**Tests:** replay "street talk" (numbers from the capture: portrait, box, text, a frame without the portrait, Layout=0); ALL PASSED.

**Confirmed (user):** street-talk fix "is working".

## 2026-11-27: quest message re-centred (build `b75ad38d`)

**User:** the green "A new quest has been added to your journal." does not look centred at the bottom (session 2184, screenshot 1).

**Measured (capture 12, 4K):** the game draws its box (0x456ABD) at 1249-1981 x 1755-1837 (layout `-T`, untouched by us), centre 1615, **305 px left of the screen centre**, with the text in it. Yet the text object (mgrn, created by the message code around `0x674891`, the same object as "Empty." / "Gained object") was set up centred: rect +0x0C..+0x18 = 0, 270, 3840, 1890 (between the letterbox bands), +0x60 = 1920, x 1573 for width 694. Every other message box in the logs is centred on 1920 (e.g. 1722-2119, 1682-2159). So the game moves this one afterwards; its centre (canvas ~269) is the middle of the view left of the HUD column (0-536.7 -> 268.3), i.e. the game centres the journal message on the play area, not the screen (also in 4:3 it would sit 51 canvas units left of the bar's centre). Where exactly it is moved was not traced.

**Change (ui_layout.inc, tooltip rules):** a one-line box, not at the cursor, bottom at canvas 400-414 (just above the HUD), centre at canvas 255-285 (`offMsg`) is treated as a message (grows from its bottom centre with TextScale when the proxy scales) and, with Layout on, moved so its centre is the screen's (`tp[4] = W/2 - centre`), its text with it. Layout=0: the game's place.

**Tests:** replay "quest message" (the capture's box/text: centred 1554-2286 with Layout, unchanged with Layout=0, an already centred message unchanged); the capture checker now knows the case (`offmsg`: bottom centre to W/2 with Layout) - session 2026-11-21-1450 capture 28 has this box (119 x 46 at 1440p, text 250%) and failed until then. ALL PASSED.

**Confirmed (user):** the quest message fix "seemed to fix it".

## 2026-11-27: credits font from the user's upscale (`[UI] CreditsFont`, build `d10d8288`)

**User:** replace cred with an attached upscale, `cred-upscale-Regular.ttf` (family "cred-upscale", 1000 UPM, 184 glyphs / 183 characters, weight 400, no licence entries). As with the text font, bundled for everyone: renamed **Soulbringer Credits** (`dist/fonts/SoulbringerCredits-Regular.ttf`, name IDs 0-6/10/13/14 like Soulbringer Text: copyright the Soulbringer Modern contributors, SIL OFL 1.1; outlines untouched, checked point for point) + `SoulbringerCredits-OFL.txt`; `make_release.sh` ships both.

**cred (offline):** 192 records, 191 drawn (187 on 4E, 4 on 4F), line 35, 'H' 21 x 19 texels at y offset 10, white FCFCFC with grey anti-aliasing (6C6C6C ... ECECEC), no outline. Used by the credits and "GAME OVER" (load `67FFEF`, session 15904). The upscale follows the game's letters closely (preview: same widths and shapes), so it is drawn **into cred's original rectangles** (layout, kerning and spacing stay the game's), not as own cells.

**Change:** `[UI] CreditsFont` = `Credits` (1; also `Soulbringer`, `Upscaled`, `1`) / `Original` (0); forces FontPages. font_hd.inc `fpg_redraw_cred`: reads `data\cred.fnt`, colour = the brighter of the two commonest colours of the glyphs on the 'H' page (`fpg_num_colours`: FCFCFC), em = `fpg_ui_em` (inset 0: 'H' 19 texels x k = 76 px at k = 4 -> em 104), codes not in the face (`GetGlyphIndicesA`) keep the game's letter (35: @ [ \\ ] { | } and most Latin-1 symbols, Ð Ý Þ ð ý þ × ÷), Œ/œ (codes 338/339) drawn from 0x8C/0x9C. `FPG_MAXW` 128 -> 192 (the widest letters, Œ ~124 px). Called per page from `fpg_redraw_page`; page wait and 4x pages include it. Shipped ini and the user's: `CreditsFont=Credits`; font + licence copied to the game's `SoulbringerModern\fonts`.

**Offline (k = 4):** `tools/credits_font_preview.py` -> `test_font_pages credits`: em 104, 156 glyphs drawn, '~' kept (the face's tilde sits high, outside cred's rectangle), 35 left to the game, nothing outside cred's rectangles changed: CREDITS PASSED; replay ALL PASSED (new "credits font" test).

**Next:** user checks GAME OVER (and the credits screen when convenient).

**Confirmed (user):** the credits font "seems to be working" (GAME OVER screenshot).

## 2026-11-27: title logo checked, left as is

**User:** the "Soulbringer" title image before the main menu looks stretched. **Found:** `data\logo.bmp` (640 x 366) is drawn by the game's start-up code with GDI (`LoadImageA` + `StretchBlt` at `0x58A2C9`, window from GetSystemMetrics) before D3d7Lib.dll is loaded (`0x6794C0` at `0x58A36F`, `0x597110` at `0x58A39A`), so the proxy cannot reach it and F11 cannot capture it. Measured on the user's screenshot (3840x2160): logo 3540 x 1351 px vs 599 x 228 in the bitmap, ratio 2.620 vs 2.627: already its true shape; the original 640x480 game showed it 31 % taller (`title_compare.png`). **User:** leave it.

## 2026-11-27: docs pass; frame rate question

**Docs:** ROADMAP tidied (HD font pages entry now lists every redrawn font; credits screen entry is the layout only; combat numbers confirmed), HD_FONTS_PLAN status updated.

**User:** is frame interpolation, or finding why the game speeds up above 60 FPS, out of scope? Would a decompilation help? **Notes:** the exe imports both `timeGetTime` (57 call sites) and `GetTickCount` (82), so much of the timing is clock-based; the speed-up above 60 FPS points at some systems stepped once per frame (GOG's `patch.dll` already has a `FrameLength` setting, see 2026-11-20). Finding and scaling those steps is possible from the proxy (it sees every frame and could also cap the rate itself); interpolation is not: the renderer gets pre-transformed screen vertices, so there is nothing to interpolate without the game's own simulation/render split (a decompilation or engine patches). Recorded in ROADMAP 0.3.

**User:** keep it as a written note; no plans for higher refresh rates without a proper decompilation, unless it can be done without one. ROADMAP 0.3 marks it "note only, not planned".

## 2026-11-27: docs check

Every repo file on the PC compared with the working copy (sizes; all equal). Leftover "to check in game" notes for fonts the user has since confirmed updated (ROADMAP: menu, name, tooltip, journal fonts); README feature row now lists the redrawn fonts instead of "Cardo Bold". Still on the PC from earlier and unused: `dist/fonts/mgrn-regular.ttf` + `mgrn-OFL.txt` (replaced by Soulbringer Text), `Cardo-Bold.ttf` stays (option); game folder `SoulbringerModern\fonts\mgrn-*`, `Procopius_Regular.ttf` (user to delete).

## 2026-11-28: settings file simplified (new format, text hook always on)

**User:** too many font and text settings; organise them cleanly by category (no need to limit what can be set), make the text hook permanent (a debug switch is fine), use the new format from now on (no reading of the old keys). Later: an in-game settings menu on a function key (kept in mind: the text settings are one table, `ts_key`, that such a menu can list).

**New layout:** `[Display]` Widescreen, MaxAspect; `[Interface]` Layout, Hud, CursorSize; `[Text]` Size, Tooltips; `[Text.Menus]` All, MainMenu, SaveList, Options; `[Text.Screens]` All, Character, Labels, Journal, Map, Credits; `[Text.Game]` All, Conversations, HudLabels, Names, Messages, PlaceNames, CombatNumbers; `[Fonts]` All (Sharp | Original), Names, Tooltips, Journal, Menu, Interface, Numbers, Credits (empty = follow All); `[Debug]` Log, AutoCapture, ScreenshotKey, Stock, TextHook (default 1), HudMouse, ConversationPortraitHold, FontPlaces (developers); hidden: FontPageScale, `[PlaceTextScale]`.

**Text sizes (font_places.inc `ts_key`, replaces `fp_group`):** every setting has a parent (item -> its category's All -> `[Text] Size` -> 200). The seven font kinds still exist inside: each takes the size of one setting (journal `Text.Screens/Journal`, tooltip `Text/Tooltips`, menu `Text.Menus/All`, interface `Text.Screens/All`, name `Text.Game/Messages`, number `Text.Game/CombatNumbers`, credits `Text.Screens/Credits`); a font place in no item, and every font object that is no place, is drawn at its kind's size. The name kind now follows **Messages**, not the NPC names: the names under the cursor are their own place (`556C6D`, item Names), and the messages players see are drawn from the second mgrn/mred objects (`0x674891` "Gained object", "Experience gained", the quest message; `0x674823` "You died!"), which are no places, so they follow the kind. (Before, `MessageTextScale` held only `556BAA`, never seen drawing, and probably changed nothing.) An item gets its own font copies only when its size differs from its places' kind (`ts_groups`), so with nothing set no code is redirected, as before.

**Fonts:** `[Fonts] All=Sharp` = every redraw on (the shipped defaults before, plus `InterfaceFont`, which was 0 in the shipped ini but on in the user's). Values: Names `SoulbringerText` or a file; Tooltips / Journal `SoulbringerText` | `Cardo`; Menu `SoulbringerUncial` (also `EagleLake`, `Uncial`) | `MedievalSharp` or a file; Interface / Numbers `Montserrat`; Credits `SoulbringerCredits`; any of them `Original`. A file (`.ttf` / `.otf`, relative to the game folder or absolute) replaces the old `Custom` + `[Debug] MenuFontFace/File/Weight` / `NameFontFace/File/Weight`: `ttf_name.inc` reads the family (name ID 1, Windows platform, US English first) and `usWeightClass` (OS/2), what GDI registers the file under. Checked on the bundled fonts: Soulbringer Text 300, Soulbringer Uncial 400, MedievalSharp 500, Montserrat ExtraBold 800, Cardo 700, Soulbringer Credits 400 = the values hardcoded before. New import: `SetFilePointer`. `FontPages` is on whenever a font is redrawn, `FontRedraw` comes from Tooltips/Journal, `FontOwnMetrics` is always 1, the Cardo / Montserrat faces are fixed. Values that cannot be used are logged once (`settings: not understood, the default is used instead: ...`).

**Old key -> new place** (for converting a development ini; the old keys are not read):

| Old | New |
|---|---|
| `[UI] Layout`, `HudLayout`, `CursorScale` | `[Interface] Layout`, `Hud`, `CursorSize` |
| `[UI] HudMouse` | `[Debug] HudMouse` |
| `[UI] TextScale` | `[Text] Size` |
| `JournalTextScale` | `[Text.Screens] Journal` |
| `TooltipTextScale` | `[Text] Tooltips`; it also sized equipment labels and place names: set `[Text.Screens] Labels` and `[Text.Game] PlaceNames` to the same value to keep them |
| `MenuTextScale` | `[Text.Menus] All` (conversations are now under `[Text.Game]`) |
| `InterfaceTextScale` | `[Text.Screens] All`; options and HUD labels now follow their own categories: `[Text.Menus] Options`, `[Text.Game] HudLabels` |
| `NameTextScale` | `[Text.Game] Names` and `Messages` |
| `NumberTextScale` | `[Text.Game] CombatNumbers` |
| `CreditsTextScale` | `[Text.Screens] Credits` |
| `MainMenuTextScale`, `SaveListTextScale`, `OptionsTextScale` | `[Text.Menus] MainMenu`, `SaveList`, `Options` |
| `CharacterTextScale`, `LabelTextScale`, `MapTextScale` | `[Text.Screens] Character`, `Labels`, `Map` |
| `ConversationTextScale`, `HudLabelTextScale`, `NpcNameTextScale`, `MessageTextScale`, `PlaceNameTextScale` | `[Text.Game] Conversations`, `HudLabels`, `Names`, `Messages`, `PlaceNames` |
| `InterfaceFont`, `NumberFont`, `CreditsFont`, `MenuFont`, `NameFont`, `TooltipFont`, `JournalFont` | `[Fonts] Interface`, `Numbers`, `Credits`, `Menu`, `Names`, `Tooltips`, `Journal` (empty = `All`) |
| `MenuFont=Custom` + `[Debug] MenuFontFace/File/Weight`; `NameFont=Custom` + `NameFontFace/File/Weight` | `[Fonts] Menu=<file>`, `Names=<file>` |
| `[Debug] TextHook` (default 0) | `[Debug] TextHook` (default 1) |
| `[Debug] FontPages`, `FontRedraw`, `FontFace`, `FontWeight`, `FontFile`, `FontOwnMetrics`, `InterfaceFontFace/File/Weight` | gone (automatic / fixed) |

**User's ini converted** (game folder): HUD right, Tooltips 300, Labels 300, Journal 250, Credits 280, Conversations 300, Names 300, Messages 300, PlaceNames 300, CombatNumbers 250, everything else at Size 200; Log=1, FontPlaces=1. Checked with the harness: font kinds 250/300/200/200/300/250/280 and only the conversation places (`6800EF`, `68017B`) with their own size (300), exactly as with the old file.

**Tests:** replay "text settings" (replaces "place groups"): the table (parents first, each font kind once, every place known and of its item's kind, none in two items), the shipped ini (every setting, Size=200, no 0.2-dev key, troubleshooting switches only in `[Debug]`, TextHook=1), the harness (`I` with `Section/Key` lines) against a separate Python implementation of the lookup on an empty ini, a worked case checked by hand, a `[PlaceTextScale]` override, the tooltip rules following Names, and 40 random settings; font file names (`f` command) for six bundled fonts and a text file refused. Two mutations caught (copies always made; values not clamped). The menu, number and credits font tests check `[Fonts] All=Sharp` with their font empty. ALL PASSED (with the game's fonts, executables and page dumps).

## 2026-11-28: 0.2 items on hold; clean upload folder

**User:** the remaining 0.2 items wait until after a playthrough (the user decides then which are still needed); document them. ROADMAP 0.2 now opens with an "On hold" list of every open item; their notes stay where they were.

**Upload folder:** `soulbringer-modern-upload` (next to `soulbringer-modern` in the test folder) holds exactly the files the repository should have, for uploading through the GitHub website: every file `.gitignore` keeps (sources, docs, tools, tests with the recorded sessions in `tests/data`, `dist` with the bundled fonts), none it excludes (build output, `release/` and the root zips: attach those to GitHub Releases; logs, executables, DLLs). Left out as well: `dist/fonts/mgrn-regular.ttf` and `mgrn-OFL.txt` (old font, replaced by Soulbringer Text; delete from the local repo). Line endings as `.gitattributes` asks (the website upload stores files as given): `.bat`, `.cmd`, `.ini` CRLF; `.sh`, `.py` LF. `.gitattributes` also marks `*.ttf` binary. On GitHub, `release/` still holds three zips from earlier uploads (0.1.0, 0.1.1, 0.2.0-dev): `.gitignore` excludes the folder, so they can be deleted there and attached to Releases instead.

## 2026-11-28: automatic builds and releases (GitHub Actions); 0.2.0-beta.1

**User:** automatic builds for the Releases page, and a new build with everything since the last zip (0.2.0-dev, 2026-11-21). Version chosen by the user: **0.2.0-beta.1** (pre-release; 0.2.0 itself waits for the playthrough); releases are created as drafts and published by the user.

**Workflow** `.github/workflows/build.yml` (windows-latest, preinstalled LLVM, Python 3.12, Git Bash): on every push to `main`, pull request or manual run: `tests/replay/replay.py` (with `CC=clang`; the game-data tests skip), `make_release.sh`, zip uploaded as an artifact. On a tag `v*`: the tag must equal `v` + `SBM_VERSION` (else the job fails), then `gh release create --draft` with the zip, `--prerelease` when the version has a `-` suffix, notes = an install line + the CHANGELOG section of the base version (`0.2.0-beta.1` -> `## 0.2.0 …`).

**Script fixes found on the way:** `build.sh` failed in Git Bash on Windows: MSYS rewrote the `lld-link` options `/dll`, `/out:` … into paths (`C:/Program Files/Git/dll`); now written as `-dll`, `-out:` … (lld-link accepts both). `build.sh` and `make_release.sh` take the Python command from `$PYTHON` (default `python3`; the Windows runner has only `python`). `make_release.sh` added `\r` to every line of `README.txt`, which already had CRLF in a Windows checkout (`autocrlf`), giving CR CR LF; now `s/\r*$/\r/`. Local check: build OK, replay ALL PASSED without game data.

**Release notes shortened (user, same day):** the full 0.2.0 CHANGELOG section was too long for the release page. Notes now come from `docs/release-notes/<version>.md` (hand-written: install, major changes, known issues), always ending with a link to `CHANGELOG.md` at the tag; without the file, only the install steps and the link. The published 0.2.0-beta.1 notes were edited by hand to the same text (`docs/release-notes/0.2.0-beta.1.md`).

**Node 20 warning fixed (same day):** GitHub warned that `actions/checkout@v4`, `setup-python@v5` and `upload-artifact@v4` target Node.js 20 (deprecated, forced onto Node 24). Moved to `checkout@v7`, `setup-python@v7`, `upload-artifact@v7` (all `runs.using: node24`); their breaking changes (fork checkout for `pull_request_target`, removed `pip-install` input, ESM) do not touch this workflow.

## 2026-11-28: EAX mapped in the no-EAX exe (static analysis; next focus: EAX via DSOAL)

**User:** EAX next (moved ahead of 0.3/0.4). Does the launcher's EAX option do anything?

**Launcher:** `EAX=1` in `GOG\SoulBringer\LauncherConfig.ini` starts `SoulbringeVC.exe` instead of `SoulbringeVCnoeax.exe`. That exe imports `EAX.DLL!EAXDirectSoundCreate` (IAT `0x6B6020`) statically; `EAX.DLL` (Creative, not shipped) is not on the user's PC, so Windows cannot start it. It also imports `DDRAW.DLL` directly, bypassing GOG's `patch.dll`. Not a usable route.

**The no-EAX exe keeps all of the EAX code.** The only difference found: at `0x698001` the EAX exe calls `EAXDirectSoundCreate`, the no-EAX exe `DirectSoundCreate` (thunk `0x69D500`, IAT `0x6B6014`). The sound system start (`0x6959B0`, called once from `0x67BEA6` with flags `[arg+8] = 0x8000` in both exes) is identical:

| What | Where |
|---|---|
| Sound settings flags (copied from the start-up argument) | `[0x3671FC0]`; bit `0x1000` = no EAX (clear in both exes) |
| Sound state flags | `[0x3671FC4]`: bit 0 = EAX on, bit 1 = another feature (set at `0x696219`, cleared at `0x69C610`) |
| EAX start-up | `0x698AF0`, called from `0x696137` if settings bit `0x1000` is clear: QueryInterface of the listener object `[0x3671FE8]` for `IKsPropertySet` (`0x6B6358`) into `[0x3672758]`, `QuerySupport(DSPROPSETID_EAX20_ListenerProperties` `0x36AA4A4`, property 1 = ALLPARAMETERS); if GET and SET are supported (`& 3 == 3`): state bit 0 on, `[0x3672740] = 2` (EAX version) |
| EAX shutdown | `0x698AA0` (from the sound shutdown, `0x6954F6`): releases `[0x3672758]`, clears bit 0 |
| Per sound | sound creation (`0x696C13`…): with the 3D flag (`+0x128` bit 8) the 3D buffer (`+0x118`, `IID_IDirectSound3DBuffer` `0x6B6368`) and, if EAX is on, its `IKsPropertySet` (`+0x13C`, `0x696DDB`) |
| Listener setters | `0x698090(props)`: one `IKsPropertySet::Set` per EAX 2.0 listener property, fields holding `0xFFF0BDC1` skipped (= "unset"); `0x698030(env)`: property 0xB (environment preset), no direct caller found |
| Buffer setters | `0x6985D0` … (`DSPROPSETID_EAX20_BufferProperties` `0x36AA4B4`), no direct caller found |
| Region table | `0x34FA15C`, 0x3C bytes per region (one listener property block), regions 0–6; current region `[0x34FA158]` (set at `0x54C5D7` from level data, clamped setter `0x491460`); `0x491400` (called from 14 screen loops) applies the current region once when it changes, or region 0 while `[0x357DB9C]` is set (set by every menu screen) |
| Region data files | loaded at start-up (`0x67BC37`, just before the sound start: `eax` + `.dat`, `fopen` `0x4551D8`, into the table); developer console commands `loadeax` (reload, `0x4914A0`, answers "Ok.") and `eax` (`0x497954`/`0x497988`). A second loader `0x4916A0` ("Dodgy eax file", "EAX data file not found") has no caller found (`eax.dat` 16 KB, `custeax.dat`: possibly unused) |
| Options menu | `opteax` is the name of an options-screen widget (`0x655717`, layout code): an EAX switch in the in-game options, to look at in game |

**Conclusion:** with a DirectSound that supports EAX 2.0 through `IKsPropertySet` (DSOAL), the no-EAX exe should switch EAX on by itself: no patch expected. To confirm in game (DSOAL log): the QuerySupport at start-up, listener sets on region changes, and what the `opteax` option does. Region data loaded at start-up: which files exactly (eax0–6 or one) to confirm with the log.

**Plan** (ROADMAP 0.5, now next): 1. session with DSOAL (`dsound.dll` + `dsoal-aldrv.dll` in the game folder, DSOAL logging on): EAX detected, region changes logged, listening check; 2. only if needed, a proxy patch; 3. bundle DSOAL + OpenAL Soft (LGPL texts, source links), install/uninstall, `[Audio] EAX` switch; 4. debug-log lines for the EAX state and region; docs.

## 2026-11-28: EAX check: log line and a 10-second message (`[Audio] EaxNotice`)

**User:** keep the no-EAX exe (the EAX exe needs Creative's `EAX.DLL` and skips `patch.dll`); install DSOAL, and have Soulbringer Modern confirm EAX is on: a log line and a short message for 10 seconds.

**Built** (`src/eax_notice.inc`, read only, nothing patched): at every EndFrame the proxy reads the game's EAX flag (`[0x3671FC4]` bit 0), version (`[0x3672740]`) and region (`[0x34FA158]`), after checking the code bytes that use them (`0x698AF6`, `0x491436`; identical in both exes). DSOAL = the loaded `dsound.dll` lies in the game folder and `dsoal-aldrv.dll` is loaded. Log (`Log=1`): `eax: on, version 2.0; DirectSound: <path> (DSOAL, …)` at the start and on every change, `eax notice: <message>`, `eax: region N` on region changes. Decision: as soon as EAX is on, or 5 s after the first frame: "EAX 2.0 on (DSOAL)", "DSOAL found, but EAX is off", or nothing (no DSOAL).

**Drawing:** the proxy draws no text of its own so far, so the message gets a texture slot of its own, `0xF0` (the game creates ~113 slots; the proxy gives up and logs it if the game ever creates `0xF0`): created at the game's `EndTextureCreation` from a copy of the font page descriptor (1024 x 1024, A8R8G8B8) so the renderer assigns it a cached copy; filled once (the renderer's own upload of a transparent page, then the GDI text written into the surface and `IDirect3DDevice7::Load`, the font redraw's routine made generic: `fpg_write_pixels`); drawn as one quad in the text bucket (bucket and fourth `AddTri` argument copied from the game's text draws) after the layout at EndFrame: centred at the top of the screen (5 % down), 1:1 at 2160 px high, Montserrat ExtraBold white on a 70 % black box, fading over the last 0.6 s. Recreated after `DestroyAllTextures`. Groundwork for the in-game settings menu (ROADMAP 0.4).

**Tests:** `tests/eax/test_eax_notice.c` (plain-C part, in the replay suite): ALL PASSED. Deployed to the test folder (SHA-1 `6654426b…`, both copies) for the in-game check with DSOAL r699. New import: `GetModuleHandleA`.

**First in-game sessions (pids 25032, 22732, DSOAL r699): EAX works.** Log: `eax: on, version 2.0; DirectSound: ...\soulbringer-testfiles\DSOUND.DLL (DSOAL, OpenAL driver dsoal-aldrv.dll loaded)`, `eax notice: EAX 2.0 on (DSOAL)`, `eax: region 0`, later `eax: region 2`: the no-EAX exe turns its EAX on by itself with DSOAL, no patch needed. **But no message on screen (user):** the game creates all its textures once, at start-up (`BeginTextureCreation` `0x6788C1` ... `EndTextureCreation` `0x678BB4`), before the first frame; the message is decided at the first frames, and the first build only created its texture once the message was known, so the slot was never created. Fixed: the slot is created at the game's `EndTextureCreation` whenever the notice is on (logged: `eax notice: texture slot F0 created`), filled once the message is known. Redeployed (SHA-1 `5e266399…`); message to confirm in game.

**Confirmed in game (user, build `5e266399`):** "EAX 2.0 on (DSOAL)" shown at the top of the screen. **Setting moved (user):** `EaxNotice` is now in `[Debug]` (next to the other on-by-default switches), not `[Audio]`; the `[Audio]` section is gone (it held nothing else). Old key not read, as for every renamed setting.

## 2026-11-28: DSOAL bundled (`third_party/dsoal/`)

**User:** may the DSOAL files be included? Then do it, committed to the repo in a third-party folder. Licences (read from the files shipped by DSOAL): DSOAL GNU LGPL 2.1 (+ {fmt} MIT), OpenAL Soft GNU LGPL 2 (+ parts under Apache 2.0, BSD 3-Clause, PFFFT). The LGPL allows shipping the unmodified DLLs with another program; conditions met: every licence text and the version files travel with the DLLs, the source of the exact commits is attached to each release (same place as the binaries), credits in the README, files unmodified. Soulbringer Modern's own code is not linked with them (the game loads `dsound.dll` itself), so its licence is unaffected.

**Files:** `third_party/dsoal/` = the user's `latest-master` download (DSOAL r699 `7ce0fbd4…`, OpenAL Soft r11050 `650d5b81…`; the same build as `DSOAL_r699.zip` in kcat/dsoal's `archive` release, SHA-256 `e9bd5ad5…`): `Win32\dsound.dll` (SHA-256 `3e85a9a4…`), `Win32\dsoal-aldrv.dll` (`5e49c1de…`), `Documentation\*.txt`, and a README (version, hashes, source, how to update). Not checked byte for byte against DSOAL's own archive (that needs a download of it).

**Release zip:** `SoulbringerModern\dsoal\` (DLLs, README, licences). **install.bat:** copies both DLLs into the game folder unless `install.bat noeax`; a `dsound.dll` already there is overwritten only if it is ours (marker `SoulbringerModern\dsoal.installed`, or identical to the bundled one, `fc /b`), otherwise left alone with a message. **uninstall.bat:** removes both only with the marker. Tested on a fake game folder (clean install, reinstall, uninstall, a foreign `dsound.dll` kept on install and uninstall, `noeax`): all as intended. **Workflow:** on a tag, `curl` the source zips of both commits (ids from line 3 of the version files) and attach them to the draft release, with a line in the notes. Replay test "dsoal bundle". Zip for testing: `soulbringer-github\SoulbringerModern-0.2.0-beta.1-eax.zip` (named apart from the released beta.1 zip).

**EAX message font (user):** Soulbringer Credits (the user's upscale of the game's credits font `cred`, bundled `SoulbringerCredits-Regular.ttf`, weight 400) instead of Montserrat ExtraBold; every character of the messages is in the face; widths at em 56: "EAX 2.0 on (DSOAL)" 552 px, "DSOAL found, but EAX is off" 752 px (texture 1024). Fallbacks unchanged (Segoe UI, Arial). Deployed to the test folder (SHA-1 `aa88b3d3…`), to check in game.

## 2026-11-28: DDrawCompat bundled (`third_party/ddrawcompat/`); installer keeps the player's own files

**User:** bundle DDrawCompat too (v0.7.2; licence BSD Zero Clause, given by the user and checked against `LICENSE.txt` at the tag: no conditions at all). **Files:** `ddraw.dll` from the user's test folder (version resource "DDrawCompat v0.7.2", i386, SHA-256 `94895cf6…`; the DLL the game has run with through all of development; not compared byte for byte with `DDrawCompat-v0.7.2.zip`, SHA-256 `a932a4dc…`), `LICENSE.txt` (from the tag), README. No `DDrawCompat.ini` shipped (the user's only sets `DisplayFilter = bicubic`, a preference).

**Installer:** `ddraw.dll` copied into the game folder only if there is none (marker `SoulbringerModern\ddrawcompat.installed`); `install.bat noddraw` (and/or `noeax`, any order) leaves it out; `uninstall.bat` removes it only with the marker and says the game may need a DDrawCompat back. **Fix found while doing it:** the DSOAL step took over a `dsound.dll` that was identical to the bundled one (wrote the marker), so `uninstall.bat` would have deleted a DSOAL the player had installed themself; now any file that was already there, identical or not, is the player's ("kept as yours", no marker). Matters for DDrawCompat above all: most players already have it.

**Tests:** replay "third-party bundle" (DSOAL and DDrawCompat). Batch files on a fake game folder, 7 scenarios: clean install (both installed, markers), install again, uninstall (nothing of ours left), the identical files already there (kept, no markers, still there after uninstall), other `ddraw.dll`/`dsound.dll` (left alone on install and uninstall), `noddraw noeax`, `noeax`: all as intended. Zip for testing: `soulbringer-github\SoulbringerModern-0.2.0-beta.1-bundled.zip` (replaces the `-eax` one).

**DDrawCompat settings file (user):** DDrawCompat's release has no `DDrawCompat.ini`; the sample is in its repository (`Tools/DDrawCompat.ini`, 0BSD). Putting its settings into SoulbringerModern.ini was looked at and dropped (user: keep it simple): DDrawCompat reads its files when the game starts (through `patch.dll`, before the renderer DLL), so our ini could only write them for the next launch, and its overlay file would override them. Shipped instead, unmodified (62 settings, all commented out): `third_party/ddrawcompat/DDrawCompat.ini`, written into the zip with CRLF, copied by `install.bat` only if the game folder has none, never removed by `uninstall.bat`. Tested on a fake game folder (clean, the player's own ini kept, `noddraw`).

## 2026-11-30: first session with DSOAL's and OpenAL Soft's logs (pid 1120)

**Settings:** `DSOAL_LOGLEVEL=3`, `ALSOFT_LOGLEVEL=3`. **Found in DSOAL's source** (`src/logging.cpp`, `src/buffer.cpp` at `7ce0fbd4`): the variable's value + 1 is the level (Disable, Error, Fixme, Warning, Trace, Debug), so 3 = Trace: it logs the EAX support checks (`BufferProp::QuerySupport`) but not the EAX settings: `Buffer::Prop::Set` is logged at Debug, i.e. **`DSOAL_LOGLEVEL=4`** (what DSOAL's `log.cmd` uses). This session therefore cannot show the reverb values; a level-4 session is needed for that.

**What it shows:** DSOAL r699 loaded `dsoal-aldrv.dll`, OpenAL Soft reports the EAX 5.0 extension. At start-up the game probes every audio output (`DirectSoundCreate` with each device GUID: TX-NR646 receiver, two monitors, Realtek digital out), asks each for EAX 2.0 listener support and releases it; then it creates its real device on the Windows default (`DirectSoundCreate(NULL)` into `0x3671FD8`) = the TX-NR646, and runs the EAX check of `0x698AF0` on it. That device stays open, with OpenAL Soft's effect slots allocated (EAX reverb). Our log: `eax: on, version 2.0`, regions 0 -> 2 -> 0.

## 2026-11-30: EAX proven end to end (session 30896, `DSOAL_LOGLEVEL=4`)

`dsoal.log` (65 MB, 1,036,252 lines for a short session; level 4 = DSOAL's Debug level, every call):
- line 1872: `BufferProp::QuerySupport(DSPROPSETID_EAX20_ListenerProperties, 1)` on the game's real device (the TX-NR646, after the start-up probe of every output), i.e. the EAX check of `0x698AF0`;
- lines 1920-1923: `BufferProp::Set(DSPROPSETID_EAX20_ListenerProperties, …)` with the data pointers `0x34FA15C`, `…160`, `…16C`, `…178` = region 0's entry of the region table: property ids `0x8000000B` (environment), `0x8000000C` (environment size), `0x80000003` (room HF), `0x80000007` (reflections); the other fields of the entry hold the "unset" marker and are skipped by `0x698090`. So in the region table entry (0x3C bytes): `+0` environment, `+4` environment size, `+0x10` room HF, `+0x1C` reflections;
- line 2007: environment from `0x34FA1D4` = `0x34FA15C + 2 x 0x3C` = region 2's entry; lines 6208-6211: region 0 again. The same 0 -> 2 -> 0 as our `eax: region` lines;
- no DSOAL error, warning or fixme line in the whole log.

All settings carry `0x80000000` (EAX 2.0 "deferred"); the game sends no explicit commit. DSOAL (`src/buffer.cpp` `Buffer::Prop::Set`, commit `7ce0fbd4`) passes them to OpenAL Soft at once (`EAXSetDirect`, which returns an error if OpenAL Soft rejects them: `E_FAIL`) and they are applied at the next `alcProcessContext`, which DSOAL calls for every immediate 3D setting and `CommitDeferredSettings` (its own comment: "alcProcessContext will commit deferred EAX settings"). The game commits 3D settings about once per frame (11,662 `Listener3D::CommitDeferredSettings`, 11,441 listener moves in this session): the first one follows each EAX change within a frame (lines 1968, 2022, 6226). So: game -> DSOAL -> OpenAL Soft's EAX reverb, applied. What is left is only how it sounds.

Level 4 logs grow ~65 MB per minute or two; level 3 (Trace) does not show the settings (DEVLOG 2026-11-30, first session).

**Portrait hold made experimental (user, 2026-11-30):** `[Debug] ConversationPortraitHold` now defaults to 0 (code default and shipped ini), in its own "Experimental" block of `[Debug]`: it needs more testing and debugging (and may cover the original behaviour). 1 = as before. The offline conversation test still exercises it (the harness keeps it on).

## 2026-11-30: the player's portrait was still stretched (fixed)

**User** (screenshots `SBM_7332_001`-`003`, opening cutscene): the player character's portrait is stretched; the NPC's is square. **Frame capture 9:** when the player speaks, the same 144 x 144 portrait sprite (`0x4A9195`, material `0x6E`) is drawn on the LEFT, canvas 12.7-156.7 x 19.1-163.1 (4K 76-940 x 86-734), with the dialogue box to its right (`0x456ABD`, canvas 159.8-309.8 x 68-114). `ui_conv_portrait` only knew the NPC's slot (470-614) and the street-talk one, so it got the stretched layout. **Fix** (`ui_layout.inc`): portrait kind 3 (the player's); squared with its left edge at `map_left` (the mirror of `map_right`: kept at its canvas distance from the left edge, `g_capL + x/sx * s`; `map_center` with HudLayout=center), the box (left edge 150-170) and its text moved by `map_left(box left) - box left`, so the gap stays. The box is drawn before the portrait, so the pre-scan of the frame notes whose portrait it is (`g_convSide`: 1 NPC, 3 player; kept across frames, reset when the conversation ends); the NPC's box rule applies unless the player's portrait is up. The portrait hold (experimental) keeps whichever portrait was drawn last. **Test:** replay "player portrait" from capture 9 (portrait 57-705, box -239.75, NPC/player alternating, Layout=0); mutation without kind 3 fails as in game. Deployed to the test folder; to check in game (the opening cutscene).

## 2026-11-30: white lines above and below wrapped text (report, fix proposed)

**User** (screenshot `SBM_14812_001`, the map item's description screen): white lines above and below the text. **Found:** the game's space characters (font records with material 0 and height 0) are added as glyphs in wrapped text and become 1/16 px tall quads after the glyph flush's ±1/32 offsets; Direct3D 7 samples pixel centres at integer coordinates, so each draws a 1 px line, 8 px wide at 200 % (4 px without the text hook: the original game does it too; first seen in session 27456, 2026-11-21, before the text hook). Not caused by the portrait or EAX work. Full report, proposed fix (collapse material-0 text quads in `ui_flush`, `[Debug] HideSpaceQuads`), tests and how to go back (last state before it: commit `580f8d8`): [`TEXT_SPACE_LINES.md`](TEXT_SPACE_LINES.md). Its section 7 answers the user's letter-spacing question: unrelated; the interface font (and numbers, credits) is drawn into the original glyph rectangles and keeps the pixel font's advances, while the own-cells fonts have natural spacing.

**Fix implemented (same day):** `ui_flush` (per quad): a text quad (`0x0042B0BC`) with material 0 gets all six vertices at its first vertex (zero area, never rasterized), frame-capture kind `Z`; `[Debug] HideSpaceQuads=1` (default; `Stock=1` turns it off; harness `SQ`). Replay test "space quads" from capture 24 (mutation: 12 of 12 triangles keep their area without the rule). To go back: `HideSpaceQuads=0`, or the DLL of commit `580f8d8` (TEXT_SPACE_LINES.md section 6).

**Confirmed in game (user, 2026-12-01):** the lines are gone from the map description. The player's portrait fix (2026-11-30) is confirmed too.

## 2026-12-01: docs pass

**User:** update all docs; CHANGELOG broken down by category; README simplified with updated install instructions. CHANGELOG rewritten by category (new features, fixes, changes, bundled software, developer tools, build and tests, known issues) for 0.2.0, 0.1.1 and 0.1.0, with the current setting names (the 0.2.0-dev names are mapped in this log, 2026-11-28). README cut down to what a player needs (features, requirements, install, EAX, frame rate, settings overview, troubleshooting, known issues), with the developer details moved to a short section pointing at CLAUDE.md, tests/README.md and docs/.

**Correction (user, 2026-12-01):** the 2026-11-20 play-test note "Cutscenes still play pillarboxed at 4:3" means the **pre-rendered videos (FMV, Bink)** only. Cutscenes played in the game engine (e.g. the opening cutscene on the jetty) use the widescreen projection like gameplay, with the conversation layout for their dialogue. README wording fixed accordingly.

## 2026-12-01: Windows XP? (notes, not tested)

**User:** GOG lists XP as the game's minimum; could the mod work there? Checked the PE headers and imports: the game, its renderer and `patch.dll` declare Windows 95/NT 4 or 2000; our `D3d7Lib.dll` imports only XP-era `kernel32`/`user32` functions (GDI loaded at run time, also XP-era) but declares 6.0 (Vista), `lld-link`'s default, which XP very likely refuses; DDrawCompat v0.7.2 and DSOAL/OpenAL Soft declare 6.0 and import Vista-only functions (and DLLs XP does not have: `dwmapi`, `bcrypt`, `avrt`, the VC++ 2015+ runtime). XP needs neither tool (DirectDraw and hardware EAX work there natively). Details, plan (`-subsystem:windows,5.01`, installer skips the tools on XP) and test checklist: [`WINDOWS_XP.md`](WINDOWS_XP.md). The user wants to revisit it; nothing changed.

**DSOAL's minimum Windows (user's question, 2026-12-01):** no official minimum in DSOAL's or OpenAL Soft's README, ChangeLog or CMake files; the binaries need Vista-only functions and the 32-bit Visual C++ 2015-2022 runtime (`MSVCP140`, `VCRUNTIME140`, `MSVCP140_ATOMIC_WAIT`), whose installer supports Windows 7 SP1+: practical minimum Windows 7 SP1. **Found with it:** that runtime is not shipped, and the game imports `DSOUND.DLL` statically, so on a PC without the 32-bit runtime the bundled DSOAL would stop the game from starting. The user's PC has it (14.51). Options (installer check, ship the runtime, a MinGW-built DSOAL): `WINDOWS_XP.md` section 5b, `third_party/dsoal/README.md`.

**Runtime check implemented (user, 2026-12-01: add it, do not ship the runtime):** `install.bat` looks for `msvcp140.dll`, `vcruntime140.dll`, `msvcp140_atomic_wait.dll` and `ucrtbase.dll` in `%WINDIR%\SysWOW64` (64-bit Windows: the game is 32-bit) or `System32` (32-bit Windows) before copying DSOAL. Missing: an `ERROR - EAX` message naming the missing files and `https://aka.ms/vs/17/release/vc_redist.x86.exe` (checked: it resolves to Microsoft's `VC_redist.x86.exe`), DSOAL not installed, and a DSOAL with our marker removed so the game starts. `SBM_RUNTIME_DIR` replaces the folder for tests. Fake game folder: present / missing / missing after an install / only `msvcp140_atomic_wait.dll` missing: all as intended. Replay test "third-party bundle" checks the batch file.

## 2026-12-01: README banner

**User:** a banner for the repository, SVG art, a derivative work without the game's assets, inspired by the user's MageBrosNative repository (`docs/branding/banner.svg` rendered to `docs/banner.png` by `tools/render_branding.py`). **Made the same way:** `docs/branding/banner.svg` (1280 x 320): a snowy night sky with a moon, hills and a jetty silhouette (the opening scene's mood), a gold tubular frame with blue orb joints (the style of the game's menus, drawn from scratch), a pentacle emblem in a gold ring, a sword, and the title "Soulbringer / MODERN" in Soulbringer Uncial with a tagline in Soulbringer Text. `tools/render_branding.py` renders it at 2560 x 640 with headless Edge, loading those two fonts from `dist/fonts` with `@font-face` (no internet). Shown as a PNG because GitHub does not load custom fonts in SVG images. First render: the sword's tip ran into the title; moved right and scaled to 0.82.

## 2026-12-01: 0.2.0-beta.2

**User:** bump the version and release through GitHub Actions. `SBM_VERSION` 0.2.0-beta.2 (a test build: 0.2.0 waits for the playthrough items); CHANGELOG markers *(after beta.1)* -> *(beta.2)*; release notes `docs/release-notes/0.2.0-beta.2.md`; tag `v0.2.0-beta.2` -> draft pre-release with the zip and the DSOAL / OpenAL Soft source (first release to carry them).

## 2026-12-01: intro cutscene, Allis takes the wrong path (on hold)

**User:** after the dialogue with the ferryman Allis (the key, at the start), the player walks on as usual, but Allis walks around his shack and in through the door; he should walk beside the player and then through the door. Seen with DDrawCompat **without** Soulbringer Modern (so not caused by the mod); correct on the user's laptop with dgVoodoo2 and a fan DirectX patch (the mod not installed there). Capping the frame rate at 60 with DDrawCompat did not fix it.

**Known so far:** GOG's `patch.dll` reads `%APPDATA%\GOG\SoulBringer\Config.ini` (absent on the user's PC, so all defaults): `[Video]` ScaleMode, WindowWidth, WindowHeight, FrameLength, Windowed; `[Input]` WrapInput, ReverseMouse, ArrowCamera, MouseCamera, MouseMulti, BackgroundKeyboard, BackgroundMouse; `[Misc]` SkipIntro, PassThrough, **SkipAiFix, SkipAiFix2** (UTF-16 strings at `0x16380`…`0x165E8`). It references `data\ai.dll` (the game's AI module), pins the process to one CPU (`SetProcessAffinityMask`) and has its own timing (`timeGetTime`, `Sleep`). Suspects: GOG's AI fixes (the fan patch may not apply them), frame rates below 60 (the game was made for 2000-era PCs; try a 30 FPS cap), the fan patch, the machine.

**Planned tests** (on hold, user): first the mod with DDrawCompat on the laptop (separates setup from machine); then on one machine, one change at a time, a new game each: `Config.ini` `[Misc]` `SkipAiFix=1`; `SkipAiFix2=1`; `FpsLimiter = flipend(30)`. Open questions: which fan patch it was and what it replaces. If it is in the game's logic: log Allis's position per frame in both cases (read-only, from the proxy), find where the routes split, trace the deciding code (scripted waypoint, collision or pathfinding, likely in `ai.dll`, not yet mapped).

## 2026-12-01: HD textures: the Nexus texture mod analysed, plan written

**User:** an unrelated Soulbringer mod on Nexus Mods loads external textures at 1024 x 1024 instead of the game's 256 x 256; analyse how (files placed in `soulbringer-github\soulbringer-nexus-texturemod`, outside the repo) and plan the same for Soulbringer Modern, building on what it proves and fixing its shortcomings. Inspected read only (hashes, PE header, strings, `llvm-objdump` of the proxy); nothing run, no code taken.

**Found:** a proxy `d3d7lib.dll` like ours (its `d3d7lib_orig.dll` is byte-identical to the original renderer). It hooks only `CreateTexture` (slots of 1-256 px with 8-bit or 16-bit sources: width and height x4, a 16x buffer per slot) and `OverWriteTexture` (FNV-1a 64 over the original-size source -> `hd\<hash>.raw` or `hd_b16\<hash>.raw` next to the DLL; found: uploaded at 4x; not found: nearest 4x upscale in software). Pack: 1,326 + 1,894 files, 5.1 GB. Shortcomings: loaded files are never freed (the game has 2 GB), every slot enlarged, per-slot buffers, a software upscale the renderer already does, the font pages enlarged too, A1R5G5B5 / palette colour. So the renderer takes 4x textures; Soulbringer Modern can read the same pack. Details, design (`[Textures] HD`, `CacheMB`), phases and tests: [`TEXTURE_LOADER_PLAN.md`](TEXTURE_LOADER_PLAN.md).

**4 GB address space (user's question):** `SoulbringeVCnoeax.exe` is not large-address-aware (`Characteristics` `0x010F` at file offset `0x10E`; with bit `0x20` set: `0x012F`, SHA-256 `1c81dc33...`); the bit must be in the exe file (read at process start). User: write it up, don't implement: [`LARGE_ADDRESS_AWARE.md`](LARGE_ADDRESS_AWARE.md).

**Same day, follow-ups (user's questions):**
- **Does the pack cover menus and HUD?** Yes. Hashing the game's texture files in `data\` (FNV-1a 64 over the file) gives the pack's names directly: 509 of 515 `*.b16` (the six-tile menu screens, the HUD pages `tpage65`-`77`, item pictures, sprite pages) and 80 of 568 8-bit `*.bin` (world and sprite pages, map; the rest are the 8-bit menu copies and unused placeholders). The HD versions are real upscales. So the game uploads these files unchanged and our lookup will find them. TEXTURE_LOADER_PLAN section 2.4.
- **Fonts?** Not in the pack (none of the four dumped font pages, nothing font-like among its sparse textures). The Nexus mod enlarges the font slots by nearest 4x: letters unchanged, original size. Our HD fonts are unaffected; the texture work keeps excluding the font slots.
- **Two switches (user):** `[Textures] Interface` (menus, HUD, item pictures, cursor) and `World` (everything else) instead of one `HD`. Sorted by hash with a shipped list `textures_interface.txt` (hashes only), made from the game's file names by `tools/texture_classes.py` and checked against how each texture is drawn (2D UI or 3D) in the measuring build. TEXTURE_LOADER_PLAN section 4.3a.
- **Memory (user: avoid crashes in long sessions):** TEXTURE_LOADER_PLAN section 4.5 rewritten: all memory allocated once at start-up at a fixed size (pack index, a file pool of `CacheMB` in 2 MB blocks, default now 64), so nothing grows or fragments the 2 GB during play; a reserve checked before slots are enlarged (`[Debug] TextureReserveMB`); only slots that get HD enlarged from the second session (slot map); every failure falls back to the original texture; `memory:` log lines; a 2-hour soak test and a 100,000-upload stress test. Also fixed: a wrong step reference in section 4.4.
- **Level textures:** every file in `levels\` that is a multiple of 32 KB, hashed at every 32 KB step as 8-bit and 16-bit 256² textures: 1 match with the pack. The level textures are stored in another form (probably `.ty7`) and built by the game at load time, so they can only be captured at upload (runtime dump).
- **In-house pack (user: in case the Nexus pack disappears):** plan in [`OWN_TEXTURE_PACK_PLAN.md`](OWN_TEXTURE_PACK_PLAN.md): back up the Nexus pack privately now; capture every texture (data files, runtime dump during the playthrough), a committed manifest of hashes, a scripted 4x upscale with seam-free tiled screens and edge padding for sprites, conversion to `hd\`/`hd_b16\`/`hd_32\`, review with overrides. Never committed; distribution is the user's call.

## 2026-12-01: HD textures phase 0: the measuring build (and the texture dump)

**User:** start the HD texture work (camera zoom on hold): first the measuring build. Built `src/texture_log.inc`, log and files only (nothing on screen changes):
- `[Debug] TextureLog=1` (with `Log=1`): at `CreateTexture` each slot's descriptor is noted (size, source code, `+0x30` flags, `+0x34` palette); ordinary slots (8-bit or 16-bit sources up to 256, never `0x4E`-`0x51` or `0xF0`) are followed. At `OverWriteTexture` the source (`w x h x bpp` bytes) is hashed with FNV-1a 64 and looked up in an index of `hd\`/`hd_b16\` in the game folder (if any): `texture: new <hash> slot .. 8/16-bit 256x256 pack hd|hd_b16|- (menu|game, t=..s)`, repeats counted. Each draw (`AddTri`/`AddTriStrip`, material = slot) adds its class to the picture the slot holds, from the first vertex's rhw (>= 0.9 flat UI, >= 0.1 UI 3D model, else world): `texture class:` lines every 60 s, after each burst of uploads (10+ then 2 s quiet) and at unload. `memory:` lines (a `VirtualQuery` walk: free, largest free block, committed private/mapped/image, reserved) at `BeginTextureCreation`, `EndTextureCreation` (surfaces made) and the call after it (video-memory copies made), every 60 s and after each upload burst. The Direct3D 7 device's texture limits once after the creation (`GetCaps`, vtable `+0x0C` of the device at `orig+0x21FC8`; `D3DDEVICEDESC7` min/max width/height at `+124`..`+136`, aspect ratio `+144`, triangle texture caps `+92`). Slots created after start-up, and slots uploaded more than 5 times in a second, are logged.
- `[Debug] TextureDump=1`: each distinct texture once as `SoulbringerModern\texture_dump\<hash>.raw` (CREATE_NEW: earlier sessions' files are kept), a line in `index.txt` (hash, bytes per pixel, size, slot, palette id, seconds, screen, pack), and each distinct palette as `palette_<fnv32>.raw`.
- `[Debug] TextureSizeTest=1` (experimental, off): ordinary slots get the renderer's double-size flag (`desc+0x30` bit `0x20`); the renderer enlarges every upload with nearest sampling, so the picture stays the same. Compares memory with and without larger surfaces, and tests the renderer's own enlargement (option C).
- New imports: `FindFirstFileA`, `FindNextFileA`, `FindClose`, `CreateDirectoryA`, `VirtualQuery`.

**Tests:** `tests/textures/test_texture_log.c` (replay test "texture log"): FNV-1a 64 test vectors and the same hash as Python's over 64 KB, names, bpp table, pack index (3,220 names), seen table (full at 7/8), rhw classes, memory sums, slot choice (mutation: without the font-slot exclusion the test fails). Replay ALL PASSED.

**`tools/texture_classes.py`:** hashes every 256x256 texture file in `data\` and its subfolders (1,463 files, 1,383 distinct pictures on the user's game) and sorts them by name: interface 675 (six-tile screens, HUD pages `tpage65`-`77`, `.b16` pictures), world 114 (`tpage0`-`64`), unsure 594 (mostly 8-bit pictures and sprite pages: decided by a session's `texture class:` lines). `--log` reports disagreements, `--pack` counts the logged textures a pack has (wherever it is), `--write` writes the list. The list is not committed until a session has checked it.

**Deployed** to the test folder (SHA-1 `38cd0c9d…`, both copies); the test ini has `TextureLog=1`, `TextureDump=1` (backup `SoulbringerModern.ini.before-texturelog`). Next: one session by the user (tests/README.md, "HD textures, phase 0").

## 2026-12-01: HD textures phase 0: first session (pid 24740)

15 minutes at 4K with `TextureLog=1`, `TextureDump=1`, no pack in the game folder (compared offline with `tools/texture_classes.py --pack`). Results in TEXTURE_LOADER_PLAN section 6a:
- 113 slots at start-up, none later, no animated slots; 745 uploads, 378 distinct (149 8-bit, 229 16-bit), 367 repeats.
- **333 of the 378 are in the Nexus pack (88 %)**: our in-game hash is the pack's file name.
- Direct3D 7 through DDrawCompat: textures up to 16384 x 16384, no power-of-two or square rule.
- Memory: free 1151 MB before the texture creation, -32 MB for the 113 surfaces, -37 MB for their video-memory copies (they live in the game's address space), then flat at 1041-1050 MB (largest block ~840 MB) during play: no leak. 69 MB for 113 slots at 256² (0.6 MB each for 128 KB of pixels): if that scales with the pixels, every slot at 4x would need ~1.1 GB, more than is free. Next: `TextureSizeTest=1` to measure the scaling.
- One palette for all 8-bit textures. The dump: 378 files + 1 palette, 39 MB, every file hashes to its name.
- Draw classes: `tpage65`-`72` are world effects, not HUD (only `tpage73`-`77` are; `tpage71` is drawn flat); tool's HUD range fixed, and where a session has drawn a texture, the drawing now decides its class. ~200 textures were drawn only through `AddTriToOrderTable` (the depth-sorted 3D list, about 1 call in 90; material = second argument), which the first build did not look at: now counted as world. Rebuilt, replay ALL PASSED, deployed (SHA-1 `a6b2e8aa…`).

## 2026-12-01: HD textures phase 0: second session (pid 2280); memory corrected; TextureSizeTest removed

16 minutes with `TextureSizeTest=1`. **The flag did nothing:** the slot table at `EndTextureCreation` shows every ordinary slot with a 256 surface. `0x1000F800` read in full (RENDERER_API "Textures"): a square power-of-two size is returned unchanged, only other sizes are doubled by desc `0x20`; every game slot is 256², so the switch can never work and was removed (code, shipped ini, test, docs; the test folder's ini line deleted). Rebuilt, replay ALL PASSED, deployed (SHA-1 `19af5483…`).

**Memory, corrected:** committed memory rose by exactly the same steps in both sessions (+30 MB at the surfaces, +18 MB at the copies); the free-space drop at the copies was 37 MB in the first and 4 MB in the second (heap reservations, not textures). The +30 MB are our 4 font pages (16 MB, 1024² 32-bit) and the game's 109 slots (13.6 MB = their pixels exactly). The first session's reading (69 MB for 113 slots, ~1.1 GB at 4x) counted the font pages and the heap's reservations as game textures: wrong. Every ordinary slot at 4x: 218 MB of surfaces plus up to as much for copies, against ~1,040 MB free: fits. TEXTURE_LOADER_PLAN section 6a corrected.

**Session 2:** 715 uploads, 335 distinct, 380 repeats; with the `AddTriToOrderTable` classes 238 textures classified (78 flat, 156 world, 4 mixed). Both sessions: 414 distinct textures, 369 in the Nexus pack (89 %). The dump has 414 textures. Phase 0 done; next phase 1 (the loader, parity with the Nexus mod).

## 2026-12-01: HD textures phase 1: the loader (built, in-game check pending)

**User:** begin phase 1. Built `src/texture_hd.inc`, called from `tl_hook` (texture_log.inc), sharing its hash and pack index:
- `[Textures] Interface`, `World`, `CacheMB` (shipped ini, new section); `[Debug] TexturePackDir` (a pack outside the game folder: the test folder points at `soulbringer-github\soulbringer-nexus-texturemod`, no 5 GB copy), `TextureReserveMB` (384).
- At the first `BeginTextureCreation`: the pack index, `SoulbringerModern\textures_interface.txt` (new, `dist/textures_interface.txt`: 668 hashes from `tools/texture_classes.py` with both phase 0 sessions; packed by `make_release.sh`), the file pool (`CacheMB` / 2 blocks of 2 MB, one `VirtualAlloc`, freed at unload), and a budget: (free - reserve) / 4 MB slots (2 MB surface + up to as much for its copy; the game used ~110 MB after its texture creation in both sessions, so 384 leaves room). 
- `CreateTexture`: ordinary 8/16-bit slots up to 256, not the font pages or `0xF0`, no size flags `0x20`/`0x80`: a 4x descriptor until the budget is used.
- `OverWriteTexture` of an enlarged slot: the renderer's record checked (enlarged 4x with the same bytes per pixel; kept at its own size -> the original pixels); class on and the pack has the file in the slot's format -> the file (pool hit, or read into the least recently used block, exact size checked) handed to the renderer; else the original enlarged 4x (nearest) into one shared static 2 MB buffer. Every failure ends in the enlarged original.
- **Changed from the plan:** no option C (record write) for uploads without HD: phase 0 showed the renderer won't enlarge square slots by itself; the shared buffer costs one copy per upload and no memory per slot.
- Tests: nearest 4x (8-bit, 16-bit, non-square), interface list parsing, file pool (least recently used, failed reads, 1000 files through 3 blocks; mutation: most-recent replacement caught), budget; the shipped ini keys, the list file (well-formed, no duplicates), its packing. Replay ALL PASSED.
- Deployed (SHA-1 `d57cf83f…`, both copies), list copied to `SoulbringerModern\`, the test ini has `[Textures]` on and `TexturePackDir` set (backup `SoulbringerModern.ini.before-hdtextures`). Next: the user's session (tests/README.md, "HD textures, phase 1").

## 2026-12-01: HD textures phase 1: first session (pid 19836, 29 minutes) ends in a crash in ai.dll

**User:** played until the game crashed; asks for optimizations. **Log and Windows' crash record:**
- Start-up as planned: pack 1,326 + 1,894 files, interface list 668, pool 32 x 2 MB, free 1084 MB -> budget 175 slots; **109 slots enlarged 4x**. Committed memory: +235 MB at the surfaces (218 MB of enlarged slots + our font pages), +66 MB at `EndTextureCreation`, and **+242 MB with the first 122 uploads** (phase 0 sessions: +30 MB there). So each enlarged slot's video-memory copy (2 MB) is made in the game's process at its first upload: **~4 MB per enlarged slot in all**, as the budget assumes.
- During play: **free memory flat at ~513 MB (largest block 305 MB)** for 25 minutes, 56 `every 60 s` lines: no leak, no growth. Without HD textures: ~1,040 MB (largest ~840 MB).
- 1,395 uploads, 441 distinct, 395 in the pack; **1,292 HD** (339 from the pool, 953 read from disk), 103 originals (not in the pack), 0 file errors. 106 of the 108 slots used got an HD texture at some point (only `5C` and `6C` never did): enlarging only slots that get HD (option B) would save ~2 slots.
- **The crash** (17:35:32, the last log line is a conversation: "...take it up with Elric in the town hall"): Windows Application Error, `SoulbringeVCnoeax.exe`, **faulting module `data\ai.dll`, `c0000005` at offset `0x32B54`** = `mov al, [edi+0x18]` (`0x10032B54`), reading a field of an object pointer returned by the AI's own code: a dangling or unset game object. **The same crash (ai.dll, `c0000005`, `0x32B54`) is in the event log on 2026-11-20 17:02:49**, eleven days before HD textures existed. So: the game's own AI bug, not memory running out (513 MB free and flat, no failed allocation in our code, no file errors). HD textures may change timing but not this pointer.

## 2026-12-01: compressed HD textures (DXT1): feasibility test built

**User:** of the two optimizations (DXT1 compression, a smaller cache), test compression first. Each enlarged HD slot costs ~4 MB (2 MB A1R5G5B5 surface + 2 MB video copy in the process); DXT1 would make it ~1 MB. The renderer lists DXT1-DXT5 in the device's formats but has no converter for them, so a DXT1 slot must be written by us (as the HD font pages are).

**Built** `src/texture_dxt.inc`, `[Debug] TextureDxtTest=1` (developer test, not in the shipped ini; the game's textures untouched): at the game's `EndTextureCreation` it creates slot `0xF1` (1024², surface code `0x10000` = DXT1, from an ordinary slot's descriptor) and `0xF2` (1024², A1R5G5B5) with committed memory logged around each; at the first frame after it writes the HD main-menu tile (`hd_b16\8d83fb2c51dd4979.raw`, a gradient without the pack) with a test square (red, green, blue, transparent) into both: `0xF1` encoded with our DXT1 encoder and written after checking the locked surface is DXT1 (FourCC, size; pitch or linear size), then `IDirect3DDevice7::Load` into its video copy; `0xF2` uploaded by the renderer. Both drawn side by side at the top left for 20 s (left DXT1, right A1R5G5B5).

**DXT1 encoder** (`dx_block`, plain C): endpoints = the two opaque pixels farthest apart (the colour box's corners picked the wrong diagonal for red-to-blue and opposed gradients, caught by the tests), 4-colour mode for opaque blocks (c0 > c1, one-colour blocks nudged), 3-colour + transparent when any pixel is transparent (the game's 1-bit alpha). Tests: 1555 conversion, solid, solid black, transparent, mixed, two-colour, gradients (largest channel error bounded); mutation (no endpoint search) caught. Replay ALL PASSED. Deployed (SHA-1 `58af2871…`); test ini `TextureDxtTest=1` (backup `SoulbringerModern.ini.before-dxttest`). Next: the user starts the game once and screenshots the two pictures.

## 2026-12-01: DXT1 test result (pid 18888): accepted, 8x less memory, no visible difference

- The renderer created slot `0xF1` with surface code `0x10000`: record codes `4 -> 10000`, surface 1024², locked as **FourCC `DXT1`**, linear size 524,288 bytes (512 KB), lock `0`, written, `IDirect3DDevice7::Load` into its video copy `0`. Drawn correctly.
- **Committed memory:** DXT1 slot +516 KB at creation, **+0 KB at its first upload**; the A1R5G5B5 slot +2,052 KB at creation and +2,048 KB at its first upload. So an HD slot as DXT1 costs ~0.5 MB instead of ~4 MB: **109 slots ~55 MB instead of ~436 MB** (the video copy of a DXT1 texture does not land in the process).
- **Quality** (user's F11 screenshot `SBM_18888_001.bmp`, the HD main-menu tile side by side): the user saw no difference; measured, mean channel difference 1.9 of 255, 1.2 % of pixels differ by more than 24 (along hard edges); zoomed 3x, slight blockiness in the smooth blue gradient. The test square's transparent quarter looks the same in both (drawn over black, so not a full transparency check).
- Conclusion: DXT1 is the way to make HD textures cheap. Next: HD slots created as DXT1, every upload (HD file or enlarged original) encoded by `dx_block` and written by us; encoding time per 1024² texture to be measured (~60 uploads per area change), with pre-compressed pack files (`hd_dxt\`, made offline) as the speed-up if needed.

## 2026-12-01: `[Textures] Compress` (DXT1, experimental, off by default) and upload timing

**User:** compression as an optional setting while testing goes on; does it help loading times (they rose noticeably with HD textures)?

**Built:**
- `[Textures] Compress=1` (shipped ini: `0`): enlarged slots are created with surface code `0x10000` (DXT1). The renderer has no DXT1 converter, so every upload into such a slot is compressed and written by us (`tdx_write`: lock, FourCC/size/pitch checked, blocks copied, `IDirect3DDevice7::Load` into the video copy) and the renderer's `OverWriteTexture` is replaced by an empty cdecl function (`th_skip`); all five game callers ignore its result (`0x492906`, `0x4929A2`, `0x4C426D`, `0x4C42DE`, `0x4C452E`: `add esp` and go on). HD files: read into the shared buffer, compressed (`dx_from_1555`, or `dx_from_8` through the slot's palette, index 0 transparent) into a pool block of 512 KB (the pool holds compressed textures: 128 at 64 MB); originals: `dx_from_small`, every 4x4 block of the 4x picture is one source pixel, so each is a solid block (`dx_solid`, RGB565-exact, black via index 1). Budget at 1 MB per slot.
- **Upload timing** (`upload time:` lines with every report, per burst and per session; QueryPerformanceCounter): hash, HD file read, enlarge/compress, our surface writes, and the renderer's time (from the end of our hook to the next renderer call). Works with HD off too (baseline).
- Tests: solid blocks exact (black, white, dark), originals enlarged 4x pixel-exact for 16-bit and 8-bit (palette, index 0 transparent), whole-texture transparency; mutation (black without index 1) caught. Replay ALL PASSED. Deployed (SHA-1 `46f9c38a…`), test ini `Compress=1`, `TextureDxtTest=0` (backup `SoulbringerModern.ini.before-compress`).

**Loading times, expected:** uncompressed, an HD upload reads 2 MB, the renderer converts 1 M pixels and copies 2 MB to video memory. Compressed: the same read, our compression instead of the renderer's conversion, a 512 KB copy. Whether that is faster depends on the compression time (the farthest-pair fit: ~120 colour distances per block, 65,536 blocks): measured by the next sessions. If compression is the slow part, pre-compressed pack files (`hd_dxt\`, 512 KB, made once by a tool) would make loads faster than today: a quarter of the reading, no conversion.

## 2026-12-01: `Compress=1` session (pid 28236): faster loads, half the memory cost, the same ai.dll crash after 2.5 minutes

- **Memory:** creation +135 MB committed (109 DXT1 slots + our font pages, pool 64 MB before), +66 MB at the copies, then **free ~900 MB, largest block 663 MB during play** (uncompressed session 19836: 513 / 305 MB; no HD: ~1,040 / ~840 MB).
- **Upload timing** (first session with the timing): first area 122 uploads in 854 ms (734 ms compressing, 100 ms our surface writes, 10 ms file reads, renderer 0: skipped); a new texture ~5-7 ms (compression), a pool hit ~0.2 ms; session 576 uploads in 2.7 s. The user: loading is clearly faster than uncompressed (no timing for that path yet).
- **Crash** (Windows Application Error 17:56:11, pid 0x6E4C = 28236): **`ai.dll` `c0000005` at `0x32B54` again** (third time: 2026-11-20 without HD textures, session 19836, this one). The log ends with a burst of 52 new textures (slots `23`-`2C`, an area load, 395 ms of our work) and then the gameplay screen `1D5EAE24`; session 19836 crashed shortly after the same screen (then "Guard Captain", a conversation). Frame rate capped at 60 by DDrawCompat (`FpsLimiter = flipend(60)`) in every session.
- **Reading:** a stale object pointer passed into the AI function at `0x10032B40`-ish (`edi`, an argument), in one place of the game (the Guard Captain's area, after loading it). Not memory. Whether HD textures make it likelier (longer area loads; the AI is timing-sensitive, cf. the Allis cutscene) is open: the deciding test is the same route with HD textures off.

## 2026-12-01: HD textures off: the ai.dll crash happens anyway (pid 21892): not caused by HD textures

**User:** `[Textures] Interface=0`, `World=0` (everything else unchanged); a session with a new save did not crash. **Windows' event log**, though: `ai.dll` `c0000005` at `0x32B54`, 18:41:32, **pid 0x5584 = 21892**, the first of the two HD-off sessions (18:40-18:41; the log has no `hd textures:` line, no file reads, no compression), same fault bucket (244567984) as the earlier ones. Its log ends with the same sequence as session 19836: the area load (52 new textures, slots `23`-`2C`), screen `1D5EAE24`, "Guard Captain", screen `AD5F65D3`, the conversation screen `B1899B05`, crash. The second HD-off session (pid 21616, 5 minutes, the new save) did not crash.

**Conclusion:** the crash is the game's own AI bug, triggered at the Guard Captain's conversation in that area, with or without HD textures (and on 2026-11-20 before they existed). Still open: whether Soulbringer Modern plays any part at all (test: the same save and conversation with `[Debug] Stock=1`, and without the mod), and whether GOG's AI fixes (`SkipAiFix`/`SkipAiFix2` in `%APPDATA%\GOG\SoulBringer\Config.ini`) change it.

**Upload timing without HD textures** (the first baseline): 268 uploads in 1,249 ms (~4.7 ms each), 20 ms of it hashing, the rest the renderer's own conversion at 256². Uncompressed HD makes that conversion 16x larger per texture (the slow loads the user saw); compressed HD skips it (~5-7 ms for a new texture, ~0.2 ms from the pool): no slower than the game without HD textures.

## 2026-12-01: the ai.dll crash analysed (`ai.dll` + `0x32B54`), and GOG's incomplete fix for it

**User:** look into `ai.dll` (old saves deleted, so the Guard Captain save is gone). Read only: `data\ai.dll` (581,632 bytes, SHA-256 `39ca26b8…`, image base `0x10000000`, one export `exchangeinterfaces`) and GOG's `patch.dll`, disassembled with `llvm-objdump`.

**The function** `0x10032A40` (thiscall, 5 arguments, `ret 0x14`) is part of the AI's pathfinding: the object holds a node count `[this+0x74]`, an array of node positions `[this+0x50]` (8 bytes each: x, y) and an array of node pointers `[this+0x4C]`. With two node indices (arguments 2 and 3) both >= 2 and below the count, it tests the straight line between the two positions (`0x10032F00`, `0x100369A0`). Otherwise (an index 0 or 1, or past the count) it takes the node pointers from the table, `edi = nodes[a3]`, `ebp = nodes[a2]` (`0x10032B09`, `0x10032B0C`), with no range or null check, calls a link test (`0x10038170` / `0x100383A0`, mode = argument 4), and at **`0x10032B54` reads a flag byte of the node: `mov al, [edi+0x18]`**, the crash. **Its result:** 0 = the two points connect, anything else = not usable. Its three callers (`0x10032C06`, `0x10033196`, `0x10033291`) count a 0 as a link and mark anything else `0xFFFFFFFF` (dropped); the function itself returns 1 in its other give-up cases (`0x10032A94`, `0x10032B48`).

**GOG's `patch.dll` already patches this function** (unless `[Misc] SkipAiFix` >= 2 in `%APPDATA%\GOG\SoulBringer\Config.ini`; absent = 0 = fix on): hooks at `ai+0x32B09` (handler `0x10001070`: index `0xF00D`, a null node or `0xBAADF00D` -> return 1 via `ai+0x32B48`), `ai+0x32B0F` (`0x100010A0`: a helper `0x10001000` calls the two node pointers valid when they are above the stack address and not `0xBAADF00D` or -1; invalid -> **jump to `ai+0x32B54`, which reads through `edi` anyway**), plus hooks at `+0x33332`, `+0x332EB`, `+0x3333B`, `+0x37F80`, `+0x37F87`, `+0x173D7` (the link tests and another path). So GOG met this bug, but its checks let a **dangling pointer** (to freed memory, e.g. `0xFEEEFEEE`-filled or released pages) through: the AI keeps a node pointer after the node is gone, and when the page is no longer mapped, `0x32B54` faults.

**When:** reproducibly at the Guard Captain's conversation in one area (sessions 19836, 21892; HD textures on or off; 2026-11-20 too): an NPC's path query hits a node the game had freed (possibly a node removed by the area/level change just before).

**Possible workaround (proposed, not built):** a code patch in our DLL at `ai+0x32B54` (8 bytes `8A 47 18 25 C0 00 00 00`, verified before patching; GOG patches only around it and jumps to it): a jump to a thunk that checks the node pointer with `IsBadReadPtr(edi, 0x1C)`; readable -> the original two instructions and back to `ai+0x32B5C`; unreadable -> `ai+0x32B48` (`pop edi/esi/ebp; mov eax, 1; pop ebx; ret 0x14`: "not usable", what GOG's own check returns for a null node, and what the callers already handle by dropping the link). It changes nothing unless the game is about to crash; an NPC then skips one broken link. `ai.dll`'s address found at run time (it may be relocated), patch re-pointed if left by the first renderer load, restored on unload; a log line per caught pointer; `[Debug] AiGuard=0` to turn it off. Testing needs the crash to come back (the old saves are gone): play on to the Guard Captain with the guard on and look for its log line.

**User (same day):** don't build the guard; report and document the bug; the user will play-test further and record every crash. New `docs/KNOWN_CRASHES.md`: how to record a crash (time, place, the save, Windows' Application Error record via a PowerShell one-liner, the session log, the on/off tests), an entry template, and entry 1 (this crash, with GOG's incomplete fix and the proposed guard). README "Known issues", ROADMAP 0.3 and CLAUDE.md point to it.

## 2026-12-01: `[Debug] Stock=1` covers every setting again (and a test keeps it so)

**User:** Stock should set everything to stock; features added since forget it. **Checked** every `GetPrivateProfile*A` the DLL makes (33 settings) against the Stock block in `init()`: not covered were `[Debug] EaxNotice` (its own texture slot and the 10-second message), `ConversationPortraitHold` (experimental) and `TextureDxtTest` (draws test pictures); HD textures were already off through `th_config(ini, g_cfgStock)`. **Fixed:** the first two in the Stock block, `TextureDxtTest` where it is read; the Stock log line names them. Staying on by design (nothing on screen changes): `Log`, `AutoCapture`, `ScreenshotKey`, `TextureLog`, `TextureDump`.
**Test** "stock" (replay.py `stock_tests`): every setting the DLL reads must be classified (switched off in the Stock block / where it is read, only mattering while a switched-off feature is on, or recording/measuring only), each "off" one must actually be assigned in the Stock block, text sizes forced to 100 %; mutations caught (EAX message left on; a new unclassified setting). Rule in CLAUDE.md "Settings". Shipped ini comment and README updated. Replay ALL PASSED.

## 2026-12-01: the Nexus Mods pack: credit and link

**User:** the pack's page is https://www.nexusmods.com/soulbringer/mods/2 ; credit and link it (no more than that). "HD Textures" by HelloKittyDeathMachine (read in the built-in browser; WebFetch got 403). Credited and linked in README (HD textures section and Credits), dist/README.txt, CHANGELOG, TEXTURE_LOADER_PLAN section 2.0 and OWN_TEXTURE_PACK_PLAN section 2.

## 2026-12-01: 0.2.0-beta.3 (local build from `texture-work`)

**User:** a zipped build of this branch, version bumped. `SBM_VERSION` 0.2.0-beta.3; CHANGELOG markers `(texture-work)` -> `(beta.3)` (HD textures, texture log/dump, upload timing, DXT test, the complete Stock, the new tests); README status line; CLAUDE.md versioning; release notes `docs/release-notes/0.2.0-beta.3.md` (for when it is published). Replay ALL PASSED; `make_release.sh` -> `release/SoulbringerModern-0.2.0-beta.3.zip` (36 files, DLL SHA-256 `ffa5ee70…`, `textures_interface.txt` 668 hashes, shipped ini defaults: HD textures on, `Compress=0`, Log/Stock/TextureLog/TextureDump 0; no game data), copied to `soulbringer-github\`. Not tagged: a tag `v0.2.0-beta.3` would make GitHub Actions draft the release.

## 2026-12-01: the `HDTextures` folder (default place for a texture pack)

**User:** a designated folder for texture packs in the game folder; the pack's layout stays as on Nexus Mods (compatibility). A first version had the player extract the whole archive into it and searched one folder deeper and the game folder too; **the user clarified: just make `HDTextures` the default folder, in the pack's own layout.** **Now:** `HDTextures\` ships in the zip with `README.txt` (`dist/HDTextures/README.txt`, CRLF via `make_release.sh`); the player copies the pack's `hd` and `hd_b16` folders into it (`HDTextures\hd\`, `HDTextures\hd_b16\`); the pack's DLLs are not needed. `tl_find_pack` (texture_log.inc) sets the folder to `<game>\HDTextures\` unless `[Debug] TexturePackDir` is set; nothing else is searched. The log names the folder; "no HD pack" says where `hd` and `hd_b16` go. Docs: README, dist/README.txt, ini comments, release notes beta.3, CHANGELOG, CLAUDE.md, tests/README, TEXTURE_LOADER_PLAN 4.2. Replay test checks the folder's README, its packing and the default in the source.

## 2026-12-01: the ai.dll crash again in a new playthrough (pid 14932); save slots repaired

**User:** another session, keeps crashing. One crash record since the HDTextures change: 22:53:11, pid 0x3A54 = 14932, **`ai.dll` + `0x32B54` again** (KNOWN_CRASHES #1). The session found the pack in `HDTextures\` (`textures: HD pack in ...\HDTextures\: hd\ 1326, hd_b16\ 1894`; 109 slots as DXT1; free memory ~867 MB in play). In this new playthrough: "Guard Captain" on screen, later an area load (65 new textures, slots `30`-`36`, `6E`-`6F`, 695 ms of our work), the gameplay screen `1D5EAE24`, a few left/right clicks in the world, crash ~5 s after arriving: reproducible by entering that area after the guard's quest and moving. The 18:51 session (pid 19080) did not crash.

**Saves:** the user had deleted the slot folders under `data\save\` (only `save.dat` left); the game wrote its 22:52:37 save ("second test. got quest frm guard", the second of the two entries in `save.dat`, 136 bytes each) to `data\s_ai.sav`, `s_main.sav`, `s_script.sav` and could not move it into a slot. **Done:** those three files and `save.dat` backed up to `soulbringer-testfiles\crash-saves\2026-12-01_ai32B54_pid14932\` (SHA-1 checked); the empty slot folders recreated (`save-2`, `save-1`, `save0`-`save6`); the three files copied into `save1` (a best guess for the second entry). KNOWN_CRASHES #1 and its "how to record" updated (never delete the slot folders).

**User (same day):** update the docs, build nothing. The crash notes in README "Known issues", dist/README.txt, CHANGELOG, the beta.3 release notes and ROADMAP 0.3 now say where it happens (the Guard Captain's conversation, and the area after his quest a few seconds after arriving and moving), that it is reproducible, and to keep the save folders; KNOWN_CRASHES #1 retitled, status "reproducible, no workaround built", the workaround heading records the user's repeated decision; CLAUDE.md "Testing on the user's PC" has the save folders and `crash-saves\`.

## 2026-12-01: UCyborg's "Better DirectX Compatibility Patch" compared (the fan patch from the Allis note)

**User:** the unofficial Soulbringer DX fix (on the laptop with dgVoodoo2: Allis walks the right path in the intro); could it show why our setup crashes in `ai.dll`? Files in `soulbringer-github\SoulbringerDXCompatPatch\` (outside the repo; ReadMe: UCyborg, 25.1.2017, "tested with retail version of the game"). Inspected read only (hashes, PE headers, imports, `llvm-objdump`); nothing run.

**What the patch contains:** three exes, and `D3d6Lib.dll` / `D3d7Lib.dll` / `sft8lib.dll` for `data\Stealth\Render\`; registry files (AppCompat flags for the launcher, the DirectDraw palette fix). **No `ai.dll`.** Its listed changes are all start-up and DirectDraw fixes: `DDCREATE_EMULATIONONLY` for the intro videos' DirectDraw, `SetAppCompatData(12, 0)` (its added `.text2` section at `0x36AC000` does only that, then jumps back to `0x69E8D0`), the renderer DLLs' `DllMain` work delayed until `LoadLibrary` returns. The renderer DLLs are the same builds as GOG's (same timestamps, 2000-04-13 / 03-14), byte-patched. **Nothing in it touches the AI or pathfinding.**

**But its exes are a different build of the game**, not GOG's exe with a patch:

| | patch (retail) `SoulbringeVCnoeax.exe` | GOG `SoulbringeVCnoeax.exe` |
|---|---|---|
| size | 3,088,384 | 3,293,184 |
| SHA-256 | `bdf48f7c…` | `4816ee96…` |
| build date (PE) | **2000-04-27** 11:20:52 | **2000-04-20** 13:20:30 |
| sections | `.text .rdata .data .data1 .rsrc .text2` | `.text .rdata .data .data1 .cms_t .cms_d .idata .rsrc .yazz` (copy-protection leftovers, most likely C-Dilla, and GOG's additions) |
| imports | DDRAW, DSOUND, DINPUT, … | **`PATCH.DLL`** (GOG's compatibility patch) + the same |

`SoulbringeVC.exe` likewise (patch 2000-04-27, GOG 2000-04-20); the launcher `Soulbringer.exe` is the same build (2000-04-25). The two `.text` sections are the same size but differ in 1.88 M of 2.84 M bytes: a separate compile a week later, with code shifted, so **none of Soulbringer Modern's addresses apply to it**. GOG's `ai.dll` is dated 2000-04-20 10:37, i.e. it belongs to GOG's (earlier) build.

**What this means for the Allis path and the `ai.dll` crash (KNOWN_CRASHES #1):** the laptop differs from this PC in more than the graphics wrapper:
1. a **later game build** (04-27), possibly with game-logic fixes, and with it possibly a **later `ai.dll`** (the patch does not ship one: the laptop's comes from its own install);
2. **no GOG `patch.dll`**: neither its AI fixes (`SkipAiFix`/`SkipAiFix2`) nor its single-CPU pin (`SetProcessAffinityMask`) nor its frame timing (`FrameLength`) are active there;
3. dgVoodoo2 instead of DDrawCompat.

**Corrected (user, same day): the laptop has the same Steam install as this PC** (so the same `data\ai.dll`, `39ca26b8…`, and the same data); the only differences are UCyborg's patch over it and dgVoodoo2 instead of Soulbringer Modern + DDrawCompat. UCyborg's patch replaces the exes (with the 2000-04-27 build, which does not import `patch.dll`) and the renderers (which import `DDRAW.dll` instead of `PATCH.dll`), so on the laptop **`patch.dll` is never loaded**. With the **same `ai.dll`**, the AI code is identical on both machines; what differs is (1) the **exe build** (04-27 vs 04-20: the exe owns the levels and the navigation data it hands `ai.dll`, and decides when they are freed), (2) **GOG's `patch.dll`** (its in-memory hooks in `ai.dll`, the single-CPU pin, `FrameLength` timing, its DirectDraw layer), (3) the wrapper (dgVoodoo2 vs DDrawCompat) and Soulbringer Modern. Leading reading: the 04-20 build GOG/Steam ship has an exe-side bug (a navigation node freed while `ai.dll` still points at it) that the later 04-27 build does not, and GOG's AI hooks treat its symptoms incompletely. To confirm on this PC: the AI-fix-off, CPU-affinity and no-mod tests, then the 04-27 exes in a separate copy without the mod (they run with the Steam data and `ai.dll` on the laptop). Laptop exe hash still to confirm (expected `bdf48f7c…`, UCyborg's).

**Tests that would separate the causes** (none run; the user's call): (a) on the laptop: SHA-256 and date of `data\ai.dll` and the exes; (b) on this PC, GOG exe: `[Misc] SkipAiFix=2` / `SkipAiFix2=1` in `%APPDATA%\GOG\SoulBringer\Config.ini` (Allis, and the backed-up Guard Captain save); (c) on this PC, a separate copy of the game with the patch's exes and **without Soulbringer Modern** (its addresses are for GOG's exe), DDrawCompat only: Allis and the backed-up save (saves between the two builds untested). If the 04-27 build fixes both, the options are porting the mod's addresses to that build (large) or finding the difference in the AI and patching it into GOG's build.

### The patch's renderer DLLs (`data\Stealth\Render\`), byte-compared with GOG's

Same size and build date as GOG's (`D3d7Lib.dll` 151,552 = our `D3d7Lib_orig.dll`, `D3d6Lib.dll` 155,648, `sft8lib.dll` 110,592). Each differs in a handful of places, and the change is the same in all three:

1. **A 5-byte jump in the CRT entry point** (`_DllMainCRTStartup`, entry `0x1001429D` in `D3d7Lib`), at the `reason == 1 or 2` branch just before the CRT init and `DllMain`: `mov eax, [0x10079DE8]` (`a1 e89d0710`, `_pRawDllMain`) replaced by `jmp 0x1001B208` (`D3d7Lib` `0x100142C3`; `D3d6Lib` `0x1001451D`; `sft8lib` `0x100097EC`).
2. **A 35-byte stub in the zero padding at the end of `.text`**: `cmp dword [flag], 1` / `mov dword [flag], 1` / `jne` -> straight to the function's `return reason` (TRUE) / otherwise the original `mov eax, [_pRawDllMain]` and back. `flag` is a dword in `.data`'s page padding (`0x10079FFC` in `D3d7Lib`). **So the first attach call does nothing** (no CRT init, no `DllMain`, i.e. the renderer's 0x368-byte global object is not created) and returns TRUE; the real start-up runs at the **next** attach-type call (`DLL_THREAD_ATTACH` when a thread is created, or a repeated call), i.e. after `LoadLibrary` has returned. That is the ReadMe's "delay execution of DllMain logic... (startup hang prevention and dgVoodoo compatibility)".
3. One relocation block added for the stub's absolute addresses (reloc directory size `0x1914` -> `0x191C` in `D3d7Lib`), the relocations of the replaced instruction dropped.
4. **`D3d7Lib` and `D3d6Lib`: the DirectDraw import renamed from `PATCH.dll` back to `DDRAW.dll`** (`.rdata` string; GOG had edited the retail renderers to take `DirectDrawCreateEx`/`DirectDrawEnumerateExA` from its `patch.dll`, DEVLOG 2026-11-20). `sft8lib` imports `DDRAW.dll` in both. So these renderers talk to whatever `ddraw.dll` is present (dgVoodoo2) directly, without GOG's DirectDraw layer, and they would work with the retail exe, which has no `patch.dll`.

**Bearing on the crash and on Allis:** none directly. The renderers do no AI, game timing or pathfinding; the changes only move the renderer's start-up and skip GOG's DirectDraw wrapper. They confirm the picture above: on the laptop **GOG's `patch.dll` is not involved at all** (neither the exe nor the renderer loads it), so its AI hooks in `ai.dll`, its CPU pin and its frame timing are absent there.

**Bearing on Soulbringer Modern:** our proxy loads `D3d7Lib_orig.dll` and calls its exports. If a player had UCyborg's `D3d7Lib.dll` installed, `install.bat` would make it our `_orig`, and its real start-up would wait for the next thread attach: if the game calls a renderer export before any thread is created, the renderer's global object is still null (untested; worth an installer check by hash, or loading GOG's/retail's original instead). Its import of `DDRAW.dll` with the GOG exe would bypass `patch.dll`'s DirectDraw wrapper (`ScaleMode`, windowing), which DDrawCompat may cover. Nothing changed.

### The three exes compared with Steam's (user: are they retail or modified GOG/Steam exes?)

- **`Soulbringer.exe` (launcher):** the same build as Steam's (2000-04-25), modified by UCyborg: a 6-byte jump at `0x4059FE` into 174 bytes of added code in `.text`'s padding (`0x406B15`), and the launcher's dialog resources edited. A modified copy, as the ReadMe's "launcher issues" fix suggests.
- **`SoulbringeVC.exe` / `SoulbringeVCnoeax.exe`: not modified Steam/GOG exes but a different release of the game.** An instruction-level diff (`llvm-objdump` of both `.text` sections, every address and the comments normalized away, GNU `diff`) gives ~765,000 instructions each, the same functions in the same order, with **~1,200 small differing places** (mostly 1-3 instructions: different constants, stack-frame sizes, a few added or removed instructions), clustered at `0x53xxxx`, `0x62xxxx`, `0x58xxxx`, `0x40xxxx`, `0x6Axxxx`, `0x43xxxx`, `0x55xxxx`. That is the same source code compiled a week later with some changes, which only the developers could produce (a third party without the source can only add jumps into padding, as UCyborg did in `.text2`).
- **Which releases** (strings): UCyborg's exe plays **`data\interplay.bik`** before `intro.bik`: the **North American release published by Interplay**. Steam's exe has no Interplay video, and its copy-protection section (`.cms_d`) holds the leftovers of being unwrapped on a **German PC**: `C:\PROGRAMME\INFOGRAMES\SOULBRINGER\SOULBRINGEVCNOEAX.EXE`, the time-zone name `(MEZ) - Mitteleurop. Sommerzeit`, `ASPI for WIN32`, and the signature of an import-rebuilding tool (`IMPREBUILD`, `(c)oded 1999 by Hankman`), plus the added `.idata`. So **Steam/GOG ship the European (Infogrames) exe of 2000-04-20 with its copy protection removed and `patch.dll` added; UCyborg's patch ships the North American (Interplay) exe of 2000-04-27**, which has no copy protection to remove and needs no `patch.dll`.
- **Open:** whether any of the ~1,200 changes touch the code that frees level or navigation data, or hands it to `ai.dll` (the crash and the Allis path). The changes are a short list, so that can be narrowed: find the exe's calls into `ai.dll`'s interfaces and the area-change code, then look at the changed places near them.

### The two builds narrowed down: same game logic; GOG's `patch.dll` is the difference (and has a crash catcher that is off by default)

**Method:** both `.text` sections disassembled (`llvm-objdump`), then compared with every address, every x87 floating-point instruction and every stack-slot offset normalized away (the compiler scheduled the floating-point code and laid out the locals differently), plus a dword diff of `.data`, `.data1` and `.rdata` with address-like values masked. Function starts approximated from call targets and code pointers.

**Result: the North American (04-27) and European (04-20) builds have the same game logic.** Of the ~1,200 raw differences, ~1,130 are floating-point scheduling and stack layout; the rest, in 70 functions, are register allocation and swapped operands of commutative adds/multiplies (e.g. `0x4501E8` and six copies of the same inlined bilinear blend, `0x621E44`, `0x633794`, `0x432094`). The only real change found: the intro-video function `0x58B1A0` plays `data\interplay.bik` before `intro.bik` (one more copy of its play loop). Data sections: the `interplay.bik` strings, two constant-pool entries moved. **The AI-facing code is the same:** the exe loads `ai.dll` at `0x44D4xx` (`LoadLibrary`, `GetProcAddress("exchangeinterfaces")`, called with the shared exe/AI block at `0x35767C8`; the AI interface pointer returned into `0x357E1B4`, read at 613 places in 207 functions); the 8 of those functions with any difference differ only by the noise above. Side note: the European exe's import table still holds Windows 9x `kernel32` addresses (`0xBFF7xxxx`), i.e. it was dumped from a running game on Windows 98, consistent with the German unwrapping leftovers.

**So the laptop's correct Allis path and missing crash do not come from the North American exe.** What is left between the two machines: GOG's `patch.dll` (not loaded on the laptop at all), dgVoodoo2 vs DDrawCompat, and Soulbringer Modern (but Allis is wrong here with DDrawCompat alone).

**GOG's `patch.dll` AI fixes, read in full** (`patch.dll` `0x10001000`-`0x10001348`, settings read at `0x10005E5F`/`0x10005E82` from `%APPDATA%\GOG\SoulBringer\Config.ini` `[Misc]`):
- **`SkipAiFix`** (default **0** = hooks **on**; `>= 2` = off): six jumps into `ai.dll` (`+0x32B09`, `+0x32B0F`, `+0x33332`, `+0x37F80`, `+0x173D7`, `+0x3292C`). Their node check (`0x10001000`/`0x10001040`) calls a pointer valid only when it is **not below the address of the check's own stack argument** and is not `0xBAADF00D` or -1. That is a memory-layout guess, not a validity test: a node allocated below the current stack is treated as broken (at `+0x32B0F` the link test is then skipped and the flag byte read anyway, `+0x32B54`), and freed memory above the stack passes. Two more (`+0x173D7`, `+0x3292C`) cap an index at `0x1000`. These hooks change pathfinding results whenever the guess is wrong, so they are a candidate for the Allis path on this PC.
- **`SkipAiFix2`** (default **2** = **off**; `0` = on; `1` = on and **beeps** (`Beep(1000, 200)`) each time it catches something): replaces the game's **per-frame AI update call** at exe `0x589FEF` (`ai->vtable[0x10](ai, [0x34FA71C], dt)`) with a jump to `0x100011E0`, which makes the same call inside a structured exception handler (`0x10001150`); an access violation in the AI update is swallowed (returns -1) and the game goes on at `0x589FF5`. **GOG wrote a crash catcher for AI crashes and shipped it switched off.** Arguments are passed through unchanged (the hook is a `jmp`, `0xE9`, written by `0x10005BD0`). It does not touch any address Soulbringer Modern patches.

**Tests this suggests** (on this PC, no build needed; the user's call): (1) `[Misc] SkipAiFix2=1`: load the crash save and walk: a beep and no crash = the crash happens inside the AI update and GOG's catcher stops it (repeated beeps = the broken node stays and the AI update is cut short every frame); a crash anyway = the faulting call comes from another of the 613 AI call sites. (2) `[Misc] SkipAiFix=2` (with `SkipAiFix2=1` as a safety net): GOG's pathfinding hooks off, i.e. the AI as on the laptop: does Allis walk the right way?

## 2026-12-01 (late): GOG's AI crash catcher stops the ai.dll crash (session 15940)

**User:** `Config.ini` `[Misc] SkipAiFix2=1` (GOG's SEH wrapper around the per-frame AI update at exe `0x589FEF`, beep per catch), Guard Captain save, area after his quest, walking: **beeps, no crash.** Session 15940 (23:51-23:54): load, Guard Captain conversation screen `B1899B05`, area loads (254, 66, 65 textures), 132 clicks, normal unload; no Application Error. So the `ai.dll` + `0x32B54` fault is raised inside the AI update, and swallowing it lets the game go on. Then `SkipAiFix=2` + `SkipAiFix2=1` (session 20704, 23:55-00:00, new game: the ferryman's key and dialogue in the log) for the Allis path: result to come from the user. Config.ini removed afterwards.

Also found in Windows' log: a **launcher crash** (`Soulbringer.exe`, call to address 0, 23:22:51, pid 4796), unrelated to the AI; KNOWN_CRASHES #2.

**Next (user's decisions):** whether to recommend `SkipAiFix2` to players (README/troubleshooting) or have the installer write it; whether to build our own guard instead (narrower: only the bad read, not the whole AI update); the catcher's side effects (beep count, NPC behaviour).

## 2026-12-01 (late): Allis path: GOG's AI hooks are the cause

**User:** with `SkipAiFix=2` + `SkipAiFix2=1` (session 20704, new game) **Allis walks beside the player to the shack door**, as on the laptop. `SkipAiFix=2` switches off `patch.dll`'s six pathfinding hooks in `ai.dll` (their node check rejects any pointer below the stack and skips the link test for it, see "The two builds narrowed down"), so those hooks change the AI's paths on this PC. The laptop loads no `patch.dll` and neither takes the wrong path nor crashes, so the same hooks are now the main suspect for the `ai.dll` + `0x32B54` crash as well (at `+0x32B0F` a "rejected" node goes straight to the read at `+0x32B54` without the link test the original code does first). **Deciding test:** the Guard Captain save with `SkipAiFix=2` only (catcher off). No crash = turning GOG's hooks off fixes both; a crash = the hooks were hiding a real dangling pointer, and the catcher (`SkipAiFix2`) stays needed. Still to hear: how often the catcher beeped in session 15940 and whether NPCs misbehaved.

## 2026-12-02: `SkipAiFix=2` alone: the crash comes back sooner (Madrigal); clean-slate test next

**User:** with GOG's pathfinding hooks off (`SkipAiFix=2`, catcher off) the game crashed on stepping into Madrigal (session 23892, 00:08:28, `ai.dll` + `0x32B54`). So the hooks cause the Allis path but not the crash: the original code meets a bad node pointer by itself, and GOG's hooks only made it rarer. The user's laptop folder also has `patch.dll`, but nothing in UCyborg's setup names it (no `patch.dll` string in his exes or renderers, nor in `ai.dll`), so it is most likely never loaded there; to confirm on the laptop with the process's module list. Steam install checked by hash (`D:\SteamLibrary\steamapps\common\Soulbringer`): Steam's exe `4816ee96…`, `ai.dll` `39ca26b8…`, original renderers (also a copy of the original `D3d7Lib.dll` in the root), DDrawCompat v0.7.2 `ddraw.dll`: the clean slate for the next test (no Soulbringer Modern, DSOAL or HD textures). KNOWN_CRASHES #1 updated.

## 2026-12-02: DX7 mode as the root problem (user's lead)

**User:** preliminary tests point at DX7 mode (perhaps together with the widescreen patch); GOG's forums advise DX6. The laptop runs in **DX6**; **in DX7 it also crashed occasionally**, without Soulbringer Modern, without `patch.dll` and with dgVoodoo2. So DX7 can crash the game with none of our changes. Consequence if confirmed: Soulbringer Modern is a proxy for `D3d7Lib.dll` only; the DX6 renderer `D3d6Lib.dll` is a different interface (54 exports vs 76: no lights, vertex/index buffers or transforms), so supporting DX6 would mean a second proxy (exe-side patches reusable; UI placement, HD fonts and HD textures reworked), or finding what in DX7 mode breaks the AI. Recorded in KNOWN_CRASHES #1 ("Lead: the DX7 renderer"). The user is testing further.

## 2026-12-02: the engine has renderer slots beyond DX6/DX7 (user: could the game use DX9?)

Strings in `SoulbringeVCnoeax.exe` and the launcher `Soulbringer.exe`: the Stealth II engine knows **14 renderer plug-in names**, all loaded from `data\Stealth\Render\`: `D3d5Lib.dll`, `D3d6Lib.dll`, `D3d7Lib.dll`, **`D3d8Lib.dll`**, `Ext1Lib.dll`, `Ext2Lib.dll`, `Ext3Lib.dll`, `FrmLib.dll`, `Fx2Lib.dll`, `Fx3Lib.dll` (3dfx), `OGLLib.dll`/`OglLib.dll` (OpenGL), `Pvr1Lib.dll` (PowerVR), `Sft8Lib.dll`, `Sft16Lib.dll` (software); the launcher reports a missing one as "Stealth II Api Violation: <name> Dll Not Found!". Only `D3d6Lib`, `D3d7Lib` and `sft8lib` ship. So a renderer of our own could take an unused slot (e.g. `D3d8Lib.dll` or `Ext1Lib.dll`) and draw with Direct3D 9 (or later) inside: the game hands every renderer the same pre-transformed triangles, textures, palettes and render states (RENDERER_API "Drawing model"; every function the game calls in DX7 exists in DX6 too), so such a renderer implements only the ~35 functions the game uses. Open: how the launcher's `Device=` value maps to the slots and whether it lists a new DLL (probably via `Detect`/`GetDllDescription`), and whether a renderer of our own avoids the DX7-mode crash (unknown until tried). Not decided; recorded as an option for the DX6 decision.

## 2026-12-02: DX6 vs DX7 renderer: frame flip compared; the frame cap is not the difference

**User:** UCyborg's ReadMe says DX7 has trouble holding v-sync at 60 FPS and the game gets glitchy when it runs too fast; could the crash be the frame cap, and could comparing the DX6 and DX7 renderers find what to fix in DX7 instead of starting over?

**Frame caps in the crashing sessions:** the test folder has DDrawCompat `FpsLimiter = flipend(60)` (confirmed in DDrawCompat's log, 00:37) and crashed; the clean Steam install's `DDrawCompat.ini` has no active setting (no limiter, `VSync = app`) and crashed too. So the crash happens both capped at 60 and uncapped; the cap alone is not the cause (frame pacing, i.e. how even the frame times are, is untested).

**`FlipScene` in both renderers (static):** the same structure (`D3d6Lib` `0x10004F30` -> device flip `0x10002F80`; `D3d7Lib` `0x10003EB0` -> `0x10001A20`), and the same flags for the game's argument: argument 1 -> `Flip(DDFLIP_WAIT)` (`0x1`, waits for v-sync), otherwise `DDFLIP_WAIT | DDFLIP_NOVSYNC` (`0x9`); DX7 adds `DDFLIP_STEREO` (`0x11`/`0x19`) only in its stereo mode. Windowed mode blits in both. So the renderers ask for v-sync the same way; UCyborg's observation is about how drivers (or wrappers) honour it under the DirectDraw 7 interface, not about different code.

**Next, to find what really differs (proposed):** (1) a thin logging proxy for `D3d6Lib.dll` (forward the 54 exports, log calls and frame times: the first step of a DX6 port anyway) and the same log from the DX7 proxy, on the same save, to compare the call streams and frame timing; (2) static: what `Detect`, `SelectDevice` and `GetStatusData` report in each renderer and where the exe reads it (does the game take other paths per renderer?); (3) frame-time histogram per session (pacing).

## 2026-12-02: renderlog, a logging proxy for both renderers (`tools/renderlog/`)

**User:** DX7 is unstable and DX6 seems fine; look into the differences; build the logging proxy.

**Built:** `tools/renderlog/renderlog.c`, compiled twice by `tools/renderlog/build.sh` into `build/renderlog/D3d6Lib.dll` (the 54 exports of the DX6 renderer, including its three C++ names `?AddTriStripToOrderTable@@...`, `?BufferLock@@...`, `?BufferUnLock@@...`) and `D3d7Lib.dll` (the 76 of `src/exports.txt`); exports and ordinals checked identical to the originals with `llvm-readobj`. No C runtime, kernel32/user32 only (own `.def` files). Each call goes through an asm stub (as in the main proxy) to the target: `<name>_orig.dll` next to the logger, or `RenderLog.ini` `[RenderLog] Target=` (e.g. Soulbringer Modern's proxy moved aside as `D3d7Lib_sbm.dll`). Log `RenderLog_<renderer>_<exe>_<pid>.log` in the game folder, identical format for both renderers: setup calls (`Detect`, `Initialise`, `SelectDevice`, `OpenMode`, `GetStatusData`, `GetDllDescription`, `StealthExtension`, ...) with arguments, results and 64-byte dumps of pointer arguments before/after; the first caller address of every renderer function; new render-state/setup (argument, result) combinations; every 10 s frames, FPS, frame-time min/avg/max and histogram, time in `FlipScene` and per scene, the `FlipScene` argument, calls per function, free memory; access violations outside Windows (a vectored handler, first in line, so also those GOG's catcher would swallow) with the faulting module and offset, the address read and its memory state, registers, `edi`/`ebp` memory state, code addresses on the stack and the last 48 renderer calls, flushed at once so a crash is recorded; totals and caller lists at unload. Readability is tested with `VirtualQuery`, not `IsBadReadPtr` (which faults on purpose and would trip the handler); faults inside `kernel*`/`ntdll` are skipped.

**Tested:** `test_renderlog.c` (no C runtime) in a scratch folder with the logger as `D3d6Lib.dll`, the original as `D3d6Lib_orig.dll` and GOG's `patch.dll` (which the original imports; without it the target does not load and the logger stops with a message box): two `GetDllDescription` calls logged with the description written into the buffer ("Stealth II: Type: Direct 3D 6 Render Dll ... Version: 1.0 (Final) ... Date: Apr 13 2000"), the deliberate access violation logged with module+offset, registers and memory states, totals at unload. `renderlog.ps1` tested on a scratch copy: `install dx6`, `remove`, `install dx7`, `remove` leave every renderer file byte-identical to before.

**Installed** in the test folder: `install dx6` (logger in the game folder and `data\Stealth\Render`, the original as `D3d6Lib_orig.dll` in both; Soulbringer Modern untouched); the launcher is on `Device=6`. Then `install dx7` as well (user: mod off): Soulbringer Modern's proxy moved aside as `D3d7Lib_sbm.dll` in both places, the DX7 logger forwarding to `D3d7Lib_orig.dll` (`RenderLog.ini`). Both loggers are installed at once; the launcher's renderer choice picks which one runs. Deployed copies match the build (SHA-1 `E3729940ABCD` DX6, `0607F645B271` DX7). **Next:** a DX6 session and a DX7 session on the same save, then compare the logs; afterwards `renderlog.ps1 remove` restores Soulbringer Modern.

## 2026-12-02: first renderlog session (21880): a DX7 crash recorded; two logger bugs fixed

**Session 21880** (13:51-13:57): both loggers installed, launcher `Device=6`. **Bug 1:** both loggers read `RenderLog.ini` `[RenderLog] Target=D3d7Lib_orig.dll` (written for the DX7 logger), so the DX6 logger forwarded to the DX7 renderer: the "DX6" `Detect` filled the device list with DX7 devices and the game then took one (`SelectDevice(5)` on `D3d7Lib`). So the session was **DX7 without Soulbringer Modern**. Fixed: one ini section per renderer (`[D3d6Lib]` / `[D3d7Lib]`); `renderlog.ps1` writes `[D3d7Lib]`; tested with a shared ini (the DX6 logger loads `D3d6Lib_orig.dll`). **Bug 2:** with the DX7 renderer the game **never calls `FlipScene`**; frames are presented inside `EndScene` (310 of 337 s spent there, about 15.5 ms per frame: the v-sync wait), so no `frames:` lines were written. Fixed: frames counted at `StartScene`; "present" time = time in `EndScene` (+ `FlipScene` if called). Rebuilt, retested, both loggers reinstalled (SHA-1 `D460D0DA34D7` DX6, `8B5726B22492` DX7).

**What the session showed** (KNOWN_CRASHES #1, "The crash recorded by renderlog"): 19,971 frames in 5.6 min (about 59 FPS); `AddTri`/`CommitTri` 38.8 M each from 18 game addresses; `OverWriteTexture` 311 calls, up to 7 ms each; then **`ai.dll` + `0x32B54` with `edi` = `0x0000AAB9`**: the node "pointer" is a small number, not freed memory, read from the node table at index `edx` = 586 with `ecx` = -1. The earlier reading "a pointer to a freed node" (2026-12-01) is corrected: the table entry is garbage (an index past the node count, or a stale table). The crash record now also dumps the path-finding object (count `+0x74`, table `+0x4C`, the looked-up entry) and 128 bytes at the main registers.

**Device numbers:** the launcher's `Device=` is a position in one device list filled by every renderer's `Detect` in turn (DX6 first: count 1 -> 9, then DX7: 9 -> 17 in this session), passed 0-based to `SelectDevice`; `Device=6` is therefore not "DX6" by name. Which entries belong to which renderer will show in the next session with the fixed DX6 logger.

## 2026-12-02: DX6 session (27124) vs DX7 session (21880): no crash in DX6; the game talks to both renderers the same way

**DX6 session 27124** (14:00-14:19, the fixed DX6 logger, target `D3d6Lib_orig.dll`, launcher `Device=1`): 65,231 frames in 18 min, 53-60 FPS, **no crash and no access violation at all** (the logger sees even ones a catcher would swallow). The Allis path was still wrong (user): that one is GOG's pathfinding hooks (`SkipAiFix`), a separate problem. **DX7 session 21880**: crash after 5.6 min (19,971 frames).

**Compared** (a script over both logs: per-frame call rates, callers, setup calls and their results, render states, memory):
- **Same conversation:** the same functions, the same game callers for the world, HUD and text (the callers seen only in DX6 are screens visited only in that session: other `StartScene`/`EndScene` sites at `0x4262D0`, `0x42D650`, `0x439B22`, `0x447570`, one `AddTri` site `0x41D42C`). Neither session calls `FlipScene`; both present in `EndScene`.
- **Same timing:** about 60 FPS in both, 15.5-15.8 ms per frame inside `EndScene` (the v-sync wait), scene building under 1 ms.
- **Same memory:** about 1,120 MB free during play in DX6 (steady), 1,098 MB at the DX7 crash.
- **Two different results**, both unused by the game: `Initialise` writes field `+0xC` of the game's init block 1 -> 2 in DX6 (DX7 leaves 1), and `SetGlobalPalette` returns 1 in DX6, 0 in DX7. The init block is a local of `0x597598` and the field is never read after the call; the palette result is ignored (`0x597464` goes on without testing `eax`).
- **Device numbers:** `Device=` is the 1-based position in the device list built by the renderers' `Detect` (DX6 adds 4 devices, DX7 8; the order follows the probe), passed 0-based to `SelectDevice`: `Device=1` was a DX6 device in this session.

**Reading:** nothing the game sees differs between the renderers in a way it uses, yet only DX7 crashes, and the crash reads a garbage entry (`0x0000AAB9`), not a freed pointer. That points at **memory being overwritten** inside the process while the DX7 renderer runs (its Direct3D 7 path, the driver, or DDrawCompat's DX7 handling), rather than at different game logic. One session each so far. **Next:** one more DX7 crash with the extended crash record (node count, table address and its memory region, the entry), to tell "index past the count" (game logic) from "table overwritten" (corruption); if overwritten, a hardware watchpoint (debug registers on the game's thread, set by the logger on that table entry) would catch the code that writes it.

## 2026-12-02: plan for the DX6 move (`docs/DX6_PLAN.md`)

**User:** skip further DX7 crash hunting; plan the move to DX6. **Looked at for the plan:** DX6's `AddTri`/`CommitTri` (`0x10006B40`, `0x10007E40`) draw deferred like DX7 (`CommitTri` adds to the bucket count at `[[0x10022DB4] + bucket*0x...+ 0x397C + 4*material]`), so the vertex re-layout carries over; unlike DX7 they check their arguments (bucket ≥ 0, material −1..0x100, count ≥ 0; a failed check writes a log and stops at `int3`, `0x100139E0`; none fired in session 27124), while DX7's `AddTri` indexes its per-material table unchecked (`0x140(%esi,%edi,4)`), one way a bad call could corrupt memory there (not proven). DX6's texture entry points are thin wrappers into a texture manager object `[0x10022B90]` (`CreateTexture` -> `0x1000A310`, `OverWriteTexture` -> `0x1000AE90`, `EndTextureCreation` -> `0x1000A9B0`, `BeginTextureCreation` -> `0x1000A2E0`), the same design as DX7's. The mod's DX7-specific code is concentrated in the texture files (`font_hd.inc`, `texture_hd.inc`, `texture_dxt.inc`, `texture_log.inc`, `eax_notice.inc`, `font_probe.inc`: renderer records `obj+0x1B54`, cache `obj+0x1F54`, device `orig+0x21FC8`, format table `orig+0x2060C`, `IDirect3DDevice7::Load`/`GetCaps`); its own renderer calls are `AddTri`, `CommitTri`, `CreateTexture`, `OverWriteTexture`, all in DX6 too. **Plan:** one source, two proxies, a renderer adapter; features by port class; six phases (DX6_PLAN section 5). ROADMAP section "DX6 move", CLAUDE.md layout and agreed order updated.

## 2026-12-02: trying to fix DX7: argument checks in renderlog; DX7 renderer is a beta

**User:** at least attempt to fix the DX7 renderer: add DX6's checks to the DX7 logger.

**What DX6 checks** (`AddTri` `0x10006B40`, `CommitTri` `0x10007E40`, `AddTriToOrderTable` `0x10007540`): count ≥ 0, material −1..0x100 (`AddTri`) / −1..0xFF (`CommitTri`), two "in a frame" flags (`[0x10022B48]`, `[0x10022B49]`); a failure goes to `0x100139E0`, which appends to **`STAssert.Txt`** and stops at `int3`. DX7 checks only "in a frame" (`[0x10078658]`) and, after the fact, "Vertex Buffer OverFlow!" in `CommitTri` (`0x100058AC`, the bucket's vertex count against the buffer's total); its handler (`0x100134C0`) appends to `STAssert.Txt`, shows a message box (`0x100134A0`) and returns. DX7 maps material −1 to the table slot `+0x13C` on purpose (`0x1000B6DD`: `material+1`), so −1 is not a bug. **No `STAssert.Txt` anywhere** (test folder, Steam install): neither renderer's checks ever failed. Strings: **the DX7 renderer is "Version:0.9(Be[ta])"**, built from `E:\Projects\StealthII\Render\D3d7Lib\Source\D3d7Lib.cpp`; the DX6 one "Version 1.0 (Final)".

**Built:** renderlog checks every drawing call (`chk_pre`/`chk_post`): count outside 0..20000, material outside −1..0xFF, bucket outside 0..15, a call outside `StartScene`..`EndScene`, a material never passed to `CreateTexture` (cleared by `DestroyAllTextures`), a `Commit` for more than the last `Add` of the same type/bucket/material, an `Add` whose returned pointer is not writable for the vertices the game writes (32 bytes each; `VirtualQuery` with a one-region cache). `CHECK` lines (each new problem/function/caller, the first 20 per problem), a count per `frames` line, totals and callers at unload. **Tested:** `tools/renderlog/test_checks.c` (a fake renderer DLL and a driver, `build.sh test`): one good Add/Commit silent, each bad call caught exactly once (`ALL PASSED`). Both loggers reinstalled in the test folder (SHA-1 `96E72CF9AA17` DX6, `B03EF2502D6E` DX7). **Next:** a DX7 session (a DX7 device in the launcher) until it crashes.

## 2026-12-02: DX7 session with argument checks (19072): calls clean; the bad entry is always the last node, index 586

**Session 19072** (DX7, Soulbringer Modern off, the checking logger): 60 FPS, **0 argument problems** in 30 intervals and in the totals; crash at 14:39:40, `ai.dll` + `0x32B54` (Windows record pid 19072), `edx` = 586 again, `ecx` = -1, `edi` = `0x00000080`. The extended crash record: path-finding object `esi` = `0x30119C34`, node count (`+0x74`, = `+0x54` used) **587**, table `0x1F1BD01C` (heap), entries 0/1 `0x16698560`/`0x16698650` (static nodes in `ai.dll`'s data, `ai+0xB8560`/`+0xB8650`), entries 2.. 0x30 apart, **table[586] = `0x00000080`**. **ai.dll structure** (static): constructor `0x10032FA0` (capacity argument `0xBB8` from `0x10003DCB`; table `+0x4C` = `malloc(cap*4)`, positions `+0x50` = `malloc(cap*8)`, `+0x54`/`+0x74` = 0); append `0x100333B0` (`table[used] = node; used++`, no capacity check); drop-last `0x100333E0` (computes the last node's links; drops it again when `[node+0x14]` != 0); search start `0x10033680` snapshots `used` into `+0x74`; `0x100330D0` restores it. Six append sites: `0x10003E19`/`0x10003E29` (`add(0)`), `0x10003E49` (the level's node array `[obj+0x2C] + i*0x30`), `0x1005E693` (static nodes `0x100AC8E0 + n*0x30`), `0x10060679`/`0x10060740` (the global extra node `[0x100B854C]`, created at `0x10060750` as `malloc(0x30)` with only `[0] = -1` set; the path-finding object pointer is `[0x100B8460]`). Both crashes hit the same slot (586 of 587) with a small number in it. Conclusion so far: not a bad renderer call; either the slot is overwritten, or a stale/uninitialised value lands there whose content depends on earlier heap/stack use (which differs per renderer). Options recorded in KNOWN_CRASHES #1 (a guard at `ai+0x32B54` in the DX7 proxy; or a hardware watchpoint on the last slot to find the writer).

## 2026-12-02: renderlog watches ai.dll's node table (hardware watchpoints)

**User:** find the writer. **Built** in `tools/renderlog/renderlog.c` (both builds; `Watch=1`, `WatchIndex=586` per renderer section): once `ai.dll` is loaded (`GetModuleHandleA`; the build checked by the 14 bytes of the append function at `ai+0x333B0`), `ai_tick` at every `StartScene` reads the path-finding object `[ai+0xB8460]` (table `+0x4C`, used `+0x54`, snapshot `+0x74`), checks every entry (`AI TABLE:` line for an entry that is not 0 and below `0x10000` or unreadable) and sets the debug registers DR0-DR3 on `table[used-1]`, `table[used]`, `table[count-1]` (if different) and `table[WatchIndex]`, break on 4-byte writes. A thread cannot load its own debug registers, so `arm_watch` executes an `int3` (`rl_arm_site`) and the vectored handler writes Dr0-Dr3/Dr7 into the exception context (`CONTEXT_DEBUG_REGISTERS`) and continues past it; only when the addresses change. Hits arrive as `0x80000004` with Dr6 bits 0-3: every writing address is listed once (`WATCH: new writer`), every bad value gets a `WATCH: BAD VALUE` block (instruction, registers, stack top, the extra node `[ai+0xB854C]` and its 48 bytes, code addresses on the stack, last renderer calls), counts in every `frames` summary. On unload the registers are cleared through the same `int3` before the handler is removed (a watchpoint left behind would fault with no handler). The access-violation block now also prints `[ai+0xB8460]`, `[ai+0xB854C]` and the watch counts. **Tested:** `test_watch.c` (the exe plays `ai.dll` via the test settings `AiModule`, `AiObjectRva`, `AiSignature=0`, `WatchIndex=3`): the bad write `0x80` into slot 3 caught with its writing instruction (`test_watch.exe+1155`), the good write into slot 5 listed, the table check reports entry 3, no fault after unload; `build.sh test`: `argument checks: ALL PASSED`, `ai watch: ALL PASSED`. Installed in the test folder (SHA-1 `31BB9ED3F046` DX6, `99F2B54B0711` DX7). Cost in game unknown: every write to a watched slot is an exception (the AI appends and drops nodes during searches).

## 2026-12-02: the watch catches the writer (session 6008): ai.dll writes a "node" that lies inside its own node table

**Session 6008** (DX7, mod off, watch on; 14:47-14:54): 60 FPS, no measurable cost from the watch (26 watched writes in the whole session). Crash `ai.dll` + `0x32B54` at frame 26790 with index 585 of 587. **Watch results:** writers of the watched slots: `ai+0x333BE` (the append, x17, good), `ai+0x2F2C5` (x3, writes 0), **`ai+0x3D15` (x3, bad `0x80`)** at frame 10255 into the old object's table (area change; that object's node array already unreadable at frame 10229, its global pointer replaced at frame 10259), **`ai+0x36496` (x2) and `ai+0x364A2` (x1), bad** at frame 26790 into slots 586/587 of the live table, just before the crash. `0x10036480(node, n, &x, &y)` copies `word [node+0x1A]`/`[node+0x1C]` into `*x`/`*y` (`0x10036494`, `0x100364A0`); here node = `&x - 4` = `0x1EF9E1B8` = `&table[585]` (table `0x1EF9D894`), reached from the link test (`ai+0x32B41` <- `0x38644` <- `0x381AB`); `table[585]` = `0x43` = `[obj+0x88]`, the node's first field. At the crash `[obj+0x54]` (used) = 595, `+0x74` = 587 (8 temporary nodes appended by the search). **Conclusion:** a node pointer into the node table is in use, so the table's memory is also handed out as something else (freed/overlapping while in use); the allocation pattern differs between the renderers. Next: which entry holds the pointer into the table and who appended it; track `ai.dll`'s `malloc` (`0x1000DFB0`) and `free` (`0x1000E0C0`) for the table's range.

## 2026-12-02: UCyborg's edits, complete list as far as the files show; user proposes a fresh start

**User's offline tests:** no combination of the original DX6 renderer and DirectDraw wrappers fixes the Allis path and the crashes; UCyborg's set (all three exes and the three renderers replaced, the root `D3d7Lib.dll` removed) fixes both, with DDrawCompat as well as dgVoodoo2; his DX6 renderer alone (DX7 disabled) does not start; with his set the FMVs no longer play (straight to the main menu). Proposal: start over from UCyborg's fixes (re-implemented, no registry files), using Soulbringer Modern as a reference.

**What UCyborg changed** (beyond his exes being the North American build, DEVLOG "The three exes compared"):
- **Game exes** (`SoulbringeVCnoeax.exe`, `SoulbringeVC.exe`): (1) the CRT start-up's `call WinMain` (`0x6AB50C`) goes to his added section `.text2` (`0x36AC000`): `GetProcAddress(GetModuleHandleA("DDRAW.dll"), "SetAppCompatData")(12, 0)` (no maximized-windowed emulation on Windows 8+), then `WinMain` (`0x69E8D0`); (2) the two `DirectDrawCreate` calls of the video player (`0x6A1637`, `0x6A2E45`) pass `(GUID*)2` = `DDCREATE_EMULATIONONLY` (written with a padded encoding, `movl $0x2, (%esp,%eiz,8)`: a hand patch). No other hand-made change is visible; a byte-exact list needs the untouched North American exe, which we do not have.
- **Launcher** `Soulbringer.exe` (the Steam build, 2000-04-25): its `LoadLibrary` wrapper (`0x4059F0`) jumps after the call (`0x4059FE`) to code added at the end of `.text` (`0x406B18`): if the loaded file is one of the 12 renderer names (strings `0x408490`... `0x4087F8`), it calls the DLL's entry point itself (`PE header +0x28`) with `DLL_PROCESS_ATTACH`, and `FreeLibrary` + failure if that returns 0; plus edited dialog resources.
- **Renderers** (all three): the CRT entry skips the first attach (DEVLOG "The patch's renderer DLLs"), so the renderer's real start-up runs at the launcher's explicit second call, or in the game at the next thread attach; `D3d6Lib`/`D3d7Lib` import DirectDraw from `DDRAW.dll` instead of GOG's `PATCH.dll`.
- **Registry files:** `AppCompatFlags` `{f6b55d0b-...}` = `0x77` (switches Windows' compatibility shims off for the launcher), and DirectDraw `Compatibility` entries with flag `0x800` for `SoulbringeVC.exe`/`SoulbringeVCnoeax.exe` (the palette fix for software mode).

**`patch.dll` imports (Steam/GOG files):** `SoulbringeVCnoeax.exe` takes `DirectDrawEnumerateA`, `DirectDrawCreate` from `PATCH.DLL`; `D3d6Lib` takes `DirectDrawCreat6` (a GOG-specific name) and `DirectDrawEnumerateA`; `D3d7Lib` takes `DirectDrawEnumerateExA`, `DirectDrawCreateEx`; `SoulbringeVC.exe`, the launcher and `sft8lib` import nothing from it. `patch.dll` exports exactly `DirectDrawCreat6`, `DirectDrawCreate`, `DirectDrawCreateEx`, `DirectDrawEnumerateA`, `DirectDrawEnumerateExA`, `SetupDefaultOptions`. So **a `patch.dll` of our own** with those exports forwarding to `ddraw.dll` would run the Steam exe and renderers without any of GOG's layer (AI hooks, one-CPU pin, frame timing, DirectDraw wrapper) and without changing a game file: the quickest test of whether GOG's layer is what UCyborg's set avoids.

## 2026-12-02: branch `compat-patch`: our own patch.dll, step 1 (pass-through)

**User:** build a derivative of UCyborg's fixes, with DDrawCompat, without his registry files, on a new branch; the FMVs do not play with UCyborg's set + DDrawCompat and must work. Branch `compat-patch` from `texture-work` (the uncommitted docs and `tools/renderlog/` carried along). Can't ship UCyborg's or the game's files (copyrighted North American exes, the game's renderers; his ReadMe has no licence), so every fix is re-done in our own DLLs for the Steam/GOG files; UCyborg credited.

**GOG's `patch.dll` exports, read:** `DirectDrawCreate` (`0x10004E50`, stdcall 12: passes to ddraw unless one of its modes returns its own object); `DirectDrawCreateEx` (`0x10004730`, 16: calls ddraw, then wraps the `IDirectDraw7` in a 12-byte wrapper object, vtable `0x100188C0`); `DirectDrawCreat6` (`0x10003980`, 12: `DirectDrawCreate`, `QueryInterface(IID_IDirectDraw4` `{9c59509a-39bd-11d1-8c4a-00c04fd930c5}`), releases the first, wraps the `IDirectDraw4`, vtable `0x100186A0`; a mode flag `[0x1001C005]`, probably `PassThrough`, skips the wrapping); `DirectDrawEnumerateA` (8: through `DirectDrawEnumerateExA(..., 1)`); `DirectDrawEnumerateExA` (12: flags forced to 1); `SetupDefaultOptions` (cdecl, no arguments, imported by nobody). GOG's code patches only `ai.dll` (six hooks) and the exe's AI update call (`0x589FEF`).

**Built** `compat/patch_dll.c` (`compat/build.sh`, no C runtime): the six exports with the same ordinals, each passing to `ddraw.dll` (loaded on the first call, not in `DllMain`; the game folder's DDrawCompat first); `DirectDrawCreat6` gets the plain `DirectDrawCreate` (what the retail renderer called; UCyborg's renderer import is named `DirectDrawCreate` again); a log of every call. Def file: stdcall names need the leading underscore written out (`_pd_DirectDrawCreate@12`), the cdecl one not. **Tested:** `compat/test_pd.c` (`build.sh test`): enumeration, `DirectDrawCreate` and `DirectDrawCreat6` through our DLL create real DirectDraw objects (`PASSED`). A test exe named `*patch*.exe` cannot start without elevation (Windows' installer detection): renamed. **Installed** in the test folder with `compat/compat.ps1` (GOG's kept as `patch_gog.dll`, ours SHA-1 `56F1FECE29CA`); the renderlog loggers stay installed (Soulbringer Modern set aside) so a crash is recorded. Next: DX6 and DX7 sessions (crash, Allis path, FMVs).

## 2026-12-02: our patch.dll, step 1 in game: NVIDIA's driver calls address 0; the exe's DirectDraw now emulated (UCyborg's fix)

**Pass-through (0.0.1):** the game exe died a second after start (16:37, 16:41, 16:46; Windows: call to address 0), and the launcher crashed too (16:37:16, 16:46:36); the launcher had opened `data\devopt.ini` to write the display options and died before writing, leaving it empty, so the next starts reported "Failed to read option from 'devopt.ini'" (moved aside as `devopt.ini.empty-20261202`). A crash recorder (vectored handler, like renderlog's) added to our `patch.dll` showed both crashes **inside NVIDIA's user-mode driver**: `nvd3dum.dll+0x1AC56F` calls address 0, reached from Windows' `ddraw.dll` through DDrawCompat's `DDRAW.dll` (game pid 30364: right after the exe's second `DirectDrawCreate`, before any renderer is loaded; launcher pid 15376: after the DX6 renderer's `DirectDrawCreat6` calls).

**Why GOG's and UCyborg's setups don't hit it:** the exe calls `DirectDrawCreate` in exactly two places, `0x6A11E7` and `0x6A29F5` (its own display/video module after `DirectDrawEnumerateA` at `0x6A1100`), the two sites UCyborg changed to `(GUID*)2` = `DDCREATE_EMULATIONONLY` in his exes. GOG's `DirectDrawCreate` (`0x10004E50`) returns its own emulated DirectDraw object (12 bytes, vtable `0x100189C8`) when its scale-mode setting selects it (`[0x1001C004]`/`[0x1001BFD7]`, set from the mode table `[0x1001BFAC]` indexed by a `Config.ini` value), and passes through only for the launcher (`[0x1001BEDC]` = the process path contains a name at `0x10018328`) or with its pass-through switch (`[0x1001C005]`). For the renderers GOG always wraps (`DirectDrawCreat6`: `IDirectDraw4` in a wrapper, vtable `0x100186A0`; `DirectDrawCreateEx`: `IDirectDraw7`, vtable `0x100188C0`). GOG's other in-exe changes are six IAT hooks (`DirectInputCreateA` `0x6B600C`, `GetTickCount` `0x6B6094`, `SetWindowLongA` `0x6B61E0`, `SetWindowPos` `0x6B61E4`, `DestroyWindow` `0x6B6224`, `CreateWindowExA` `0x6B6254`) and the AI-update hook; nothing the exe needs is left for `patch.dll` to fill in. `BINKW32.DLL` is untouched (identical to `data\BINKW32.DLL_org`).

**0.0.2:** `DirectDrawCreate` called from the main exe's image (return address inside `SizeOfImage`) passes `(GUID*)2`, as UCyborg's exes do; the renderers' DirectDraw stays on the hardware path. Smoke test passed; installed (SHA-1 `440F0AA13DE1`). Expected: the game starts; the FMVs may not show with DDrawCompat (the user saw that with UCyborg's set); the launcher's DX6 crash is not addressed yet.

## 2026-12-02 (late): DDrawCompat as the suspect; UCyborg's patch and the DX6 move on hold

**User:** following a Steam forum post, the game ran with **no wrapper**, `SoulbringeVCnoeax.exe` in **Windows 7 compatibility mode** and the launcher's DX7 option; played well past where the DDrawCompat sessions crashed in `ai.dll`, without a crash. Limits: about 1080p at most (4K crashes), choppy frame pacing. Other players also report trouble with DDrawCompat in this game; the same post had no luck with dgVoodoo2 or UCyborg's patch.

**Decision (user):** assume DDrawCompat was the problem for now and look for another wrapper (the crash comes early, so each candidate is judged quickly); if none fits, make the changes ourselves. **UCyborg's patch work is on hold, documented only** (`compat/README.md`), and so is the DX6 move (`docs/DX6_PLAN.md`), whose premise came from DDrawCompat sessions. The branch had grown too large: the unmerged `texture-work` commits and this work are to be split up (KNOWN_CRASHES #1 keeps the heap-layout caveat).

**Test folder as parked:** our `patch.dll` (GOG's kept as `patch_gog.dll`), DDrawCompat's `ddraw.dll` and the renderlog proxies (`*_orig.dll`, `RenderLog.ini`) are still installed there; remove them (`compat\compat.ps1 remove`, `renderlog.ps1 remove`, delete `ddraw.dll`) before testing a wrapper.

## 2026-12-02 (night): DXWrapper replaces DDrawCompat

**User:** DXWrapper (elishacloud, 1.9.8700.25, `Dd7to9`) is the best candidate. The screen flickered at first; the fix was **`SingleProcAffinity = 1`** (the game on one CPU core), which DDrawCompat does on its own. Then a play test: **not a single crash in the places where the game crashed early under DDrawCompat**. Decision: make DXWrapper the bundled wrapper instead of DDrawCompat.

**User's tested `dxwrapper.ini`** (non-default values): `Dd7to9=1`, `SingleProcAffinity=1`, `EnableVSync=1`, `FullscreenWindowMode=1`, `LimitPerFrameFPS=60`. DXWrapper's log from that session: version 1.9.8700.25, CPU mask `0x1`, `__COMPAT_LAYER` = `DWM8And16BitMitigation RunAsAdmin HighDpiAware` (no Windows 7 layer).

**Built (branch `dxwrapper`, from `texture-work` + the crash-analysis commit):**
- `third_party/dxwrapper/`: the stub `ddraw.dll` and `dxwrapper.dll` (both 32-bit, unmodified, taken from the user's Steam folder; SHA-256 in its README, not compared with the release download), `License.txt`, `dxwrapper.ini` (the user's file with a header comment), `README.md`. `third_party/ddrawcompat/` removed (in git history).
- `make_release.sh` packs `SoulbringerModern\dxwrapper\`. `install.bat` (`:install_ddraw`, option `noddraw` kept): replaces a DDrawCompat that an earlier `install.bat` installed (marker `ddrawcompat.installed`; its `DDrawCompat.ini` stays), copies `dxwrapper.ini` only where there is none, then `ddraw.dll` + `dxwrapper.dll` only where the folder has neither (an identical `ddraw.dll` is kept as the player's), marker `dxwrapper.installed`. `uninstall.bat` removes both DLLs by that marker, or an old DDrawCompat by its marker; never `dxwrapper.ini`.
- Replay test "third-party bundle" checks DXWrapper (SHA-256s, 32-bit, licence notice, the five settings plus `EnableDsoundWrapper`/`HandleExceptions`/`DDrawCompat` off, packing, markers, the old DDrawCompat marker).
- README, dist/README.txt, CHANGELOG (*(next)*), workflow release notes, tests/README, ROADMAP ("Wrapper evaluation"), KNOWN_CRASHES #1, CLAUDE.md.

## 2026-12-02 (night): the ai.dll crash attributed to DDrawCompat; fixing it paused

**User:** the `ai.dll` crash is related to the wrapper used at first (DDrawCompat), which is why other wrappers were tried. **Pause anything to do with fixing the `ai.dll` crash.** The README should no longer list the crash as a known issue, and should attribute it to DDrawCompat.

**Done:** README and dist/README.txt: the known issue removed (the save-folder advice kept); the update notes say beta.2/beta.3 bundled DDrawCompat, under which the game crashed, and that `install.bat` replaces it with DXWrapper. CHANGELOG: the known issue moved to Fixes *(next)*. KNOWN_CRASHES #1: a note at the top (attributed to DDrawCompat, work paused, analysis kept) and a new status. ROADMAP 0.3: the `ai.dll` item paused; alt-tab item now on top of DXWrapper. CLAUDE.md priority 12. The beta.3 release notes are left as they were published.

## 2026-12-02 (night): 0.2.0-beta.4

**User:** a new build on the Releases page. `SBM_VERSION` 0.2.0-beta.4; CHANGELOG *(next)* items now *(beta.4)*; release notes `docs/release-notes/0.2.0-beta.4.md` (new since beta.2, because beta.3 was never on the Releases page: DXWrapper instead of DDrawCompat, `dxwrapper.ini`, HD textures, `Stock=1`). The workflow needed no change (its fallback notes already name DXWrapper). The README credits no longer list DDrawCompat.

## 2026-12-02 (night): review of HD textures for a 4096² pack, and of compression quality

**User:** the Nexus pack's author plans an update with 4096 × 4096 textures; review how the loader scales with size given the memory limit. And: is there a compression format close to lossless? Asked for a detailed write-up in an existing doc.

**Written:** TEXTURE_LOADER_PLAN section 9 (status line, risks, phases 2c/2d, open questions 8-9 updated; ROADMAP 2c/2d; OWN_TEXTURE_PACK_PLAN 5.4 points to it). Findings, from the code and the 2026-12-01 measurements (DDrawCompat):
- A 4096² file fails `th_read`'s exact-size check (`TH_K = 4`): every slot falls back to the enlarged original, silently. `TH_BLOCK`, `g_thUp`, `g_thDxtTmp` and the budget are all sized for 1024².
- Per slot: ~4 MB at 1024² uncompressed, ~16 MB at 2048², ~64 MB at 4096² (A1R5G5B5 surface plus video copy); DXT1 ~0.5 / 2 / 8 MB. With ~650 MB usable: 4096² uncompressed ~10 slots of ~109; DXT1 4096² ~870 MB, does not fit; DXT1 2048² ~220 MB, fits.
- Load time scales ×16 from 1024² to 4096²: renderer conversion ~1.2 s per uncompressed texture, our DXT1 ~80-110 ms; a raw 4096 pack would be ~80 GB.
- At 4K a 256 menu tile covers ~1,150 screen pixels: 1024² is ~0.9 texture pixel per screen pixel, 2048² ~1.8; slots have one mip level, so more does not show and can shimmer. 2048² is the useful limit; 4096² is best as a source averaged down.
- DXT1 loses only through four colours per 4×4 block (alpha exact, RGB565 endpoints ≥ the game's RGB555). BC7 (near-lossless) needs Direct3D 11; DXT3/5 give the same colour; P8 is not offered by modern D3D9 drivers. Our `dx_block` uses the two farthest pixels as endpoints, no refinement, 3-colour mode only with transparency.
- Plan: L1 any scale, L2 `MaxSize` ceiling with averaging, L3 DXT1 above 1024², L4 offline conversion, L5 4 GB optional; Q1 measure DXT1 error over the pack, Q2 better encoder, Q3 interface uncompressed / world DXT1, Q4 quality gate. First: measure memory per slot under DXWrapper. Nothing built.

## 2026-12-02 (night): HD textures on the graphics card only; integrated graphics

Two additions to TEXTURE_LOADER_PLAN section 9 (nothing built):
- **9.9, graphics-card-only HD textures** (the second idea from the earlier memory discussion, next to DXT1): keep each slot's system-memory surface at the game's 256² and make only the renderer's video-memory cache texture large, filled through one shared staging surface. Basis: the DXT1 test's video copy cost +0 KB in the process, the A1R5G5B5 one +2 MB. Unknown whether DXWrapper (Direct3D 9) keeps a copy in the process; first step G0, `[Debug] TextureVramTest`, measures it on the desktop and on an integrated-graphics laptop. Risks: replacing the renderer's refresh for HD slots, lost surfaces after alt-tab (re-write from the kept hash).
- **9.10, integrated graphics** (user: their laptop has Intel integrated graphics): shared memory and low bandwidth make DXT1 the default there; 1024² is already 2 texels per screen pixel at 1080p; offline conversion spares a slower CPU; `[Textures] Quality=Auto/Low/Medium/High` profiles chosen from `GetDeviceIdentifier` (vendor `0x8086`), `GetAvailableVidMem` and the screen size, logged, ini values win; a README note on picking the high-performance GPU on two-GPU laptops. Phases 2e and 2f, decisions 9.12.

## 2026-12-02 (night): what DXWrapper offers for HD texture memory

**User:** can DXWrapper's features (it loads extra DLLs into the game) help with the memory problem? Then: check another AI's answer (`D3d9to9Ex`, anisotropic filtering, the ASI loader, a 4 GB patch).

**Read:** README, all 25 wiki pages, `AllSettings.ini`, and the conversion source (`ddraw/IDirectDrawSurfaceX.cpp/.h`, `IDirectDrawX.cpp`, `d3d9/d3d9.cpp`, `IDirect3D9Ex.cpp`, `IDirect3DDevice9Ex.cpp`, `Settings/Settings.h`; master, partly as summaries).

**Findings** (TEXTURE_LOADER_PLAN 9.11):
- Loading DLLs (`LoadCustomDllPath`, `LoadPlugins`) adds no memory: same 32-bit process. No 4 GB option; no texture replacement, size or pool settings; the emulation settings add copies.
- As bundled (`Dd7to9`, plain Direct3D 9), every DirectDraw texture, system- or video-memory, is created in `D3DPOOL_MANAGED`: a copy in the process for each. A device reset copies every texture into `LostDeviceBackup` first. So 9.9 (graphics-card-only textures) saves little as bundled, and our DDrawCompat-era memory numbers may not hold.
- `D3d9to9Ex=1`: `Dd7to9` goes through `d9_Direct3DCreate9` (9Ex object); the Ex device's `CreateTexture` turns `MANAGED` into `DEFAULT` + `DYNAMIC` with no copy. Could take the texture copies out of the 2 GB for every slot without code; open: whether the Ex device is forced for `Dd7to9`, driver mappings of dynamic textures (integrated graphics), upload speed, stability.
- `AnisotropicFiltering` does set sampler states (the wiki says little effect); world surfaces at an angle only.
- The other AI's "2048 cap", "the game's loader must parse the format" and "4 GB patch needed" do not apply (our loader reads the files; the limit is memory).

**Next:** G0a: the same play stretch with HD textures and `TextureLog=1`, `D3d9to9Ex` 0 vs 1, desktop and laptop (decision 9.12 #7). G4 (our own Direct3D 9 textures) only if G0a and G0 fail.

## 2026-12-02 (night): more for integrated graphics

**User:** suggestions for optimizing for integrated graphics; add them to the docs. TEXTURE_LOADER_PLAN 9.10 now has: a player list for today (power mode, lower resolution, v-sync and the 60 FPS cap, anisotropic filtering and anti-aliasing off, `Compress=1` / `World=0` / a lower `CacheMB`, `ShowFPSCounter`, the high-performance GPU, `SingleProcAffinity` on a performance core), and steps P3 (read HD files ahead on a background thread; Direct3D calls stay on the main thread), P4 (size textures to the screen; mip levels only if P0 shows bandwidth limits), P5 (time our own hooks on the laptop against `Stock=1`). `D3d9to9Ex` also brings DXWrapper's `FLIPEX` swap effect (less overhead in borderless fullscreen). DXVK and 4096² textures are to avoid on integrated graphics. Nothing built; P0 (laptop baseline) first.

## 2026-12-02 (night): G0a, `D3d9to9Ex` measured: worse

**Test** (new test folder `Soulbringer-testfiles`, beta.4 DLL, DXWrapper, `Log=1`, `TextureLog=1`, HD on with `Compress=1`, same save; RTX 5080, 4K): run 1 `D3d9to9Ex=0` (session 26400, 15 min, 1,873 uploads), run 2 `D3d9to9Ex=1` (session 17544, 8 min, 535 uploads). DXWrapper logged a plain Direct3D 9 device in run 1 and `IID_IDirect3DDevice9Ex` in run 2.

| | 9Ex off | 9Ex on |
|---|---|---|
| free after EndTextureCreation | 1,205 MB | 1,205 MB |
| free after the first 122 uploads | 1,010 MB | 817 MB |
| free in play (average / lowest) | 1,005 / 1,001 MB | 684 / 671 MB |
| private committed in play | ~573 MB | ~957 MB |
| largest free block | 813 MB | 491 MB |
| our surface writes, first 122 uploads | 24 ms | 151 ms |

**Result:** 9Ex costs ~320 MB more of the 2 GB, not less; the jump comes with the first uploads, so the driver keeps `DEFAULT`+`DYNAMIC` textures in memory mapped into the process. `D3d9to9Ex` stays 0. Run 1 is also the first HD measurement under DXWrapper: with DXT1, ~1,005 MB free in play, flat over the session; compressing HD files at load time cost ~6-10 ms each (0.5-0.8 s at area changes). Both runs ended cleanly. DXWrapper's log shows 98 access violations within 2 ms at start-up in `KERNEL32` (`IsBadReadPtr`, caught; most likely our `readable()` probes); no effect seen.

**Next:** run 3 (`Compress=0`, 9Ex off) for the uncompressed cost under DXWrapper; optional run 5 without HD textures; the laptop (P0).

## 2026-12-03: run 3, uncompressed HD textures under DXWrapper

**Test:** session 12436 (2026-12-02 23:37 to 00:00), same folder and save, `D3d9to9Ex=0`, `Compress=0` (uncompressed 4×, pool 32 × 2 MB, budget up to 205 slots), 960 uploads, 331 in the pack.

| | Run 1, DXT1 | Run 3, uncompressed |
|---|---|---|
| free in play (average / lowest) | 1,005 / 1,001 MB | 838 / 806 MB |
| private committed in play | ~573 MB | ~735 MB |
| largest free block | 813 MB | 649 MB |
| time per upload (all) | ~3 ms (1,748 in 5.6 s) | ~45 ms (789 in 35.8 s, 35.5 s in the renderer) |
| first area, 122 uploads | 0.77 s | 4.45 s |

**Result:** uncompressed HD costs ~170 MB more than DXT1 under DXWrapper, less than the ~380 MB predicted from the DDrawCompat numbers; all 109 slots fit with room to spare. The real cost is time: the renderer's own conversion of a 1024² A1R5G5B5 upload takes ~45 ms, so every area change pauses ~3-4.5 s; with DXT1 our writes replace it (~3 ms). DXT1 is the better default on both counts, especially for laptops (decision 9.12 #8). DXWrapper's log again shows ~99 caught access violations at start-up with 9Ex off, so they are not from 9Ex (likely our `readable()` probes). Session ended cleanly.

**Next:** optional run 5 (no HD textures) for the HD share of memory; the laptop baseline (P0) with run 1's settings.

## 2026-12-03: compressed HD textures on by default

**User:** after runs 1-3, "default on". `[Textures] Compress` now defaults to 1 in `th_config` and the shipped ini; `Compress=0` keeps uncompressed textures. The log line no longer says "experimental". README, `dist/README.txt`, `dist/HDTextures/README.txt`, CHANGELOG (Changes) and the replay test's shipped-ini check updated. Stock is unchanged: `Compress` only matters while HD textures are on, and Stock turns those off. The quality check (TEXTURE_LOADER_PLAN Q1) is still to do.

## 2026-12-03: disk cache of compressed HD textures; CacheMB 128

**User:** do optimizations 1 (compress each HD texture once and keep it on disk) and 2 (a larger file cache), from the run 1-3 data: compression was 4.8 s of 5.6 s of upload time; 449 reads for 303 textures.

**Built** (`src/texture_hd.inc`, TEXTURE_LOADER_PLAN 9.13): `[Textures] DiskCache=1` (default, with `Compress=1`): on a pool miss, `SoulbringerModern\texture_cache\<hash>.dxt` is read if its 64-byte header (`ThDcHead`: magic, `TH_DC_VERSION`, size, format, hash, the pack file's size and write time from `FindFirstFileA`, FNV-1a 64 of the palette for 8-bit) matches; otherwise the pack file is read, compressed and the cache file written (`CREATE_ALWAYS`; three write errors stop writing for the session). `[Textures] CacheMB` default 128 (was 64). Summary line now counts `from the disk cache`, `read and compressed` and `written`. Shipped ini, README, `dist/README.txt`, `dist/HDTextures/README.txt`, CHANGELOG; replay test: shipped values and `DiskCache` in Stock's FOLLOW list; `tests/textures`: header equality (size, palette, time, version, format). Build and replay pass. **Not yet tested in game.**

## 2026-12-03: disk cache tested in game: area changes 10-80 ms

**Test:** the disk-cache build in the test folder (`Compress=1`, `CacheMB=128`, `DiskCache=1`, cache folder empty), two sessions of the same route: A (session 15884, 00:16-00:23) and B (session 9512, 00:24-00:25).

**Result:** A compressed and wrote 246 textures (2,643 ms of 2,899 ms upload time; area changes 370-510 ms, the first area 1.4 s). B read 246 from the disk cache and compressed only 5 new ones: 679 uploads in 254 ms, area changes 10-80 ms, the first area 52 ms. 251 cache files of 524,352 bytes each (127 MB). Free memory in play ~940 MB (the 128 MB pool costs 64 MB more than before). Both sessions ended cleanly, no file or write errors. TEXTURE_LOADER_PLAN 9.13.

## 2026-12-03: CacheMB back to 64

**User:** "set it back to 64". With the disk cache, a texture that leaves the in-memory pool is read back from `texture_cache` in about 1 ms instead of being compressed again (6-10 ms), so the 128 MB pool no longer earns its extra 64 MB (free memory in play ~940 MB with 128 against ~1,005 MB with 64 in run 1). Default 64 again in `th_config`, the shipped ini, the replay test, CLAUDE.md; the CHANGELOG line for 128 removed (never released).

## 2026-12-03: HD packs up to 4096 x 4096 (L1 + L2)

**User:** the Nexus pack's update keeps its format and only grows to 4096 x 4096; build the support now.

**Built** (TEXTURE_LOADER_PLAN 9.14): the pack index accepts 1024/2048/4096 files and keeps each file's side (`tl_pack_side_of`, `tl_pack_side`, largest side and file); the slots' scale is decided at start-up (`th_slot_scale`: 4x, or 8x/16x when the pack has larger files, never above `[Textures] MaxSize`, default 2048); each upload resamples its file when its scale differs (`dx_from_scaled`: averaged through the palette, transparency by majority, compressed; `th_resample_raw` uncompressed; smaller files nearest); read buffer, pool blocks and the compressed-original buffer sized at start-up (allocated only above today's 2 MB / 512 KB); budget per slot from the block size; `TH_K` gone (`g_thKs`, `g_thK[slot]`). With today's 1024 pack nothing changes (4x, same buffers, the existing disk cache stays valid). Shipped ini `MaxSize=2048` (Stock: FOLLOW); README, `dist/README.txt`, `dist/HDTextures/README.txt`, CHANGELOG, ROADMAP, CLAUDE.md. Tests: sides, slot scale, MaxSize rounding, file scales, uncompressed and compressed averaging. Build and replay pass.

**Test pack:** `tools/hd_test_pack.py` made `Soulbringer-testfiles\HDTextures_test4096\` from the real pack and session 9512's log: 126 textures at 4096, 125 at 2048 (each pixel repeated, so averaging gives the original back exactly), 2,969 hard-linked; spot-checked.

**Played 2026-12-03 00:48 (session 15376, desktop, 4K, DXWrapper, Compress=1, MaxSize=2048, CacheMB 64):** the pack was recognised (largest 4096 x 4096), slots enlarged 8x (2048 x 2048, DXT1, 2 MB each), pool 32 x 2 MB; 853 HD uploads (69 from the pool, 464 from the disk cache, 320 read and compressed), 76 original, 0 file errors, clean unload. All 320 pack textures were recompressed: the old 1024 cache files did not match (other size and source), as designed.
- **Memory:** free in play ~580-610 MB (lowest 577 MB, largest block 388 MB) against ~940-1,000 MB with the 1024 pack (session B). About 400 MB more in use: 109 slots x 1.5 MB more (~165 MB), the same again for DXWrapper's managed copy of each texture, and ~34 MB of start-up buffers (32 MB read buffer for a 4096 16-bit file). Every slot is 8x, including the enlarged originals and the 1024 files.
- **Load times, first time (compressing):** area changes 2-4.5 s (17-50 ms per upload, nearly all of it compression; file reads 40-155 ms per burst). **From the disk cache:** 41-51 ms for 52-63 uploads (~0.8 ms each).
- **Disk cache:** 2 MB per texture (642 MB for 320 textures, against ~160 MB at 1024). The whole pack at 2048 would be ~6.4 GB.
- **User:** no further testing needed; support for larger packs is considered working. The test folder is back on the real pack (`TexturePackDir` empty); its disk cache recompresses the 320 textures once.

## 2026-12-03: logs in SoulbringerModern\logs; frame captures a switch

**User:** logs should have their own folder (each session makes one); can they be smaller? Frame captures are valuable (used with F11 screenshots), so make them an ini option rather than shrinking them.

**Measured:** in session 17544 (12.5 MB) the frame captures were 12.0 MB (32 captures, gameplay ones truncated at 6,000 calls), of which ~11.2 MB were world triangles and their CommitTri lines; everything else ~0.5 MB.

**Built:** the log is opened as `SoulbringerModern\logs\<yyyy-mm-dd>_<hh-mm-ss>_<exe>_<pid>.log` (folders created; the time is the process's start time from `GetProcessTimes`, so both renderer loads of a session still share one file; without it `<exe>_<pid>.log`). New `[Debug] FrameCapture` (default 0, shipped 0, Stock: RECORD): 0 = no frame captures at all (`AutoCapture` forced off; F9 and the screenshot key still write their MARKER lines; the screenshot is taken at the next frame as when a capture ends). kernel32 imports `GetProcessTimes`, `FileTimeToLocalFileTime`, `FileTimeToSystemTime`. Shipped ini comments for Log, FrameCapture, AutoCapture, ScreenshotKey; tests/README, CLAUDE.md, KNOWN_CRASHES, dist/README.txt, CHANGELOG, tool usage lines. Not built: a limit on the number of logs kept (offered, not chosen). The test folder has `FrameCapture=1`; its old logs stay in the game root.

**Font dumps (same day; user: own folder too, keep them on for font debugging):** `font_probe.inc`'s files (`SBM_fontpage_<slot>_<w>x<h>x1.raw` 1 MB each, `SBM_fontsurf_<slot>.raw` 4 MB each, `SBM_palette.raw`; ~21 MB, overwritten every session with `Log=1`) go to `SoulbringerModern\font_dump\` (`fp_dump_path`, folders created at the first dump), and only with the new `[Debug] FontDump=1` (default 0, shipped 0, Stock: RECORD); the font log lines are unchanged. The test folder has `FontDump=1`; its old dumps stay in the game root. The font tools take the folder as their argument.

**Shipped builds write no debug logs (same day, user: "double check"):** checked every `[Debug]` key the DLL reads, its code default and the shipped value: `Log`, `FrameCapture`, `FontDump`, `TextureLog`, `TextureDump`, `TextureDxtTest`, `FontPlaces` were already 0; `AutoCapture` now 0 too (shipped and code default; it only acts with `FrameCapture=1`). `ScreenshotKey=F11` stays (a key, active only with `Log=1`). DXWrapper's own `dxwrapper-<exe>.log` (bundled `DisableLogging = 0`) stays on: the user asked only about Soulbringer Modern's logs. Replay: the shipped ini's six logging keys must be 0. The test folder keeps its own settings (logs, captures, font dumps on).

## 2026-12-03: PC specs in the log; user and computer names hidden

**User:** include the machine's specs in the logs (for hardware-specific optimisations); hide the user name; no personal information besides PC specs.

**Built** (`src/sysinfo.inc`): `si_log_specs` writes `system:` lines once per log file (at the renderer's first load, when the file is still near-empty): Windows (`RtlGetVersion`, registry `EditionID`, `DisplayVersion`, `UBR`; 64-bit by `IsWow64Process`; `__COMPAT_LAYER`), CPU (`cpuid` brand string, `GetNativeSystemInfo` logical processors), memory (`GlobalMemoryStatusEx`), every graphics adapter once (`EnumDisplayDevicesA`; vendor from the PCI id; `DriverVersion` and `HardwareInformation.qwMemorySize` from its `Control\Video\{...}\0000` key, 64-bit view), the desktop mode (`EnumDisplaySettingsA`), and where `ddraw.dll`/`dsound.dll` come from (game folder: DXWrapper / DSOAL or not; else Windows'). `si_mask` runs on every log line in `put()` (noinline, static buffer): the path segment after `\Users\` or `\Documents and Settings\` becomes `<user>`, and the `USERNAME`, the profile folder's name and `COMPUTERNAME` (2+ characters, whole words, case-insensitive) become `<user>`/`<pc>`. Nothing else personal is read (no serials, MAC, monitor names or hardware ids). All functions outside the existing imports are found with `GetProcAddress` (advapi32 for the registry), so the import table is unchanged. Test: `tests/log/test_sysinfo.c` (masking cases, Windows names, vendors, MB), wired into the replay ("log privacy and PC specs"). Run natively on the user's PC: Windows 10 IoTEnterprise 22H2 (19045.7846), Ryzen 9 9950X3D (32 logical), 63 GB, RTX 5080 (16,303 MB, driver 32.0.16.2114, desktop) + AMD Radeon integrated (2,048 MB), 3840 x 2160 at 144 Hz; the profile path came out as `C:\Users\<user>\...`. Not yet seen in a game log.

## 2026-12-03: DXWrapper research: mouse, DPI, logging; texture glitches by layer

**User questions:** can the mod fix odd texture glitches or is that DXWrapper's job; where are DXWrapper's mouse and DPI settings (DDrawCompat had DPI options); its log may stay on.

**Findings** (bundled template, `dxwrapper.dll` strings, DXWrapper's log of 2026-12-03 01:42):
- **Mouse:** `[d3d9] EnableCursorClip` works as is; `[dinput8] FixHighFrequencyMouse`, `MouseMovementFactor(X/Y)`, `MouseMovementPadding(X/Y)` act only with `[Compatibility] Dinputto8 = 1`, which stays 0 (our DirectInput mouse patch for the HUD, untested together).
- **DPI:** no template setting; DXWrapper sets DPI awareness itself at start (`ConfigureDpiAwareness`, the newest of `SetProcessDpiAwarenessContext`/`SetProcessDpiAwareness`/`SetProcessDPIAware`); the log said "DPI awareness was already configured by the process" because the user's exe has Windows' high-DPI override (`__COMPAT_LAYER=HighDpiAware`, also in our `system:` line). Hidden key `DisableHighDPIScaling` in the DLL, apparently on by default, values unconfirmed. DDrawCompat offered a choice of awareness mode; DXWrapper does not.
- **Logging:** `DisableLogging = 0` stays (user).
- **Texture glitches:** split by layer (what we can fix: pictures, UVs, per-draw sampling states through the Direct3D 7 device; what DXWrapper/the driver handle) and a four-step triage: TEXTURE_LOADER_PLAN 9.15.

Written up in `third_party/dxwrapper/README.md` ("Other settings") and TEXTURE_LOADER_PLAN 9.15; the README's compatibility-mode note now says the high-DPI override is fine. Nothing changed in the shipped files.

## 2026-12-03: DXWrapper settings revisited; older DDrawCompat may not crash

**DXWrapper full settings:** the release in `soulbringer-github\dxwrapper\` has the same `dxwrapper.dll` as ours (same SHA-256); its `AllSettings.ini` lists every key (179 vs 128 in our template). The test folder now uses it (backup `dxwrapper.ini.bak-2026-12-03`). Findings (DXWrapper source `Settings.h`/`Settings.cpp`, `ddraw/IDirectDrawX.cpp`, `d3d9/IDirect3D9Ex.cpp`, wiki):
- **DPI:** `[Compatibility] ConfigureDpiAwareness` = 1 system-aware, 2 unaware, 3 unaware GDI-scaled, 4 per-monitor, 5 per-monitor v2; 0 or missing = 1 (`DisableHighDPIScaling` is the old key, used only when it is unset). Ignored while the exe has Windows' high-DPI override ("already configured by the process"). Our README's "no DPI setting" is wrong.
- **Mouse:** `[d3d9] EnableCursorClip` works alone; every `[dinput8]` key needs `Dinputto8 = 1` (kept 0); a nonzero speed/padding key turns on `FixHighFrequencyMouse`. Focus: `HideWindowFocusChanges`, `DdrawFilterActivateApp`. `DdrawEnableMouseHook` (wiki) is not in our build.
- **Resolution switches at the FMVs** (user): the Bink intro opens DirectDraw at 640x480, the game at 3840x2160. `FullscreenWindowMode = 0`: both exclusive fullscreen; `= 1` forces `EnableWindowMode` and gives a borderless window but still sets the monitor to the game's size (`Utils::SetDisplaySettings` in `UpdatePresentParameter`). Candidate: `[Dd7to9] DdrawUseNativeResolution = 1` (device kept at the desktop size, the game's `SetDisplayMode` no longer resizes it) + `DdrawMaintainAspectRatio = 1`; not tested yet.
- **Switches:** `Dd7to9 = 1` forces `EnableDdrawWrapper` on (not needed separately). `DDrawCompat = 1` is DXWrapper's built-in DDrawCompat, v0.3.2 by default (`DDrawCompat20`/`21` older, `32` wins); only the `[DDrawCompat]` keys, none of narzoul's own options; `SingleProcAffinity` sets `DDrawCompatNoProcAffinity`.
- **Minimum working settings** (user): `Dd7to9`, `EnableVSync`, `LimitPerFrameFPS = 60`, `SingleProcAffinity` (prevents slowdown).

**Older DDrawCompat (user, 17:19):** `DDrawCompat32 = 1` with `Dd7to9 = 1`: no crash so far. The `ai.dll` crashes were under narzoul's v0.7.2, so older DDrawCompat versions may work; needs testing. Caveats and test plan: KNOWN_CRASHES #1 ("Lead: maybe only newer DDrawCompat versions crash"); the session was short and DXWrapper's log shows no sign of DDrawCompat running beside `Dd7to9`.

**Mouse and final test settings (user, 17:35-17:41):** `Dinputto8 = 1` + `FixHighFrequencyMouse = 1`: DXWrapper redirected the game's DirectInput 7 to 8 (`dinputto8 v1.1.122.0`) and our HUD mouse patch hooked DXWrapper's device and worked (`hud mouse:` lines). No felt difference: the game reads the mouse only with `GetDeviceState` (totals), which the fix does not target (inferred). Turned off again. The user is done with DXWrapper settings: the test folder keeps `Dd7to9`, `SingleProcAffinity`, `EnableVSync`, `LimitPerFrameFPS = 60`, `ConfigureDpiAwareness = 5`, `ShowFPSCounter`, everything else at the defaults (`FullscreenWindowMode = 0`). The FMV resolution switches remain (accepted as good enough).

## 2026-12-03: where UCyborg's set fixes Allis's path: it never loads GOG's patch.dll

**User:** find where the Allis (Allis Ham) path fix is in UCyborg's patch: the exes or the DX7 renderer? (UCyborg's Steam post: his exes are the retail build, GOG's an older one with an older script file.)

**Renderers, byte diff against the Steam/GOG originals** (same timestamps, same section layout): `D3d7Lib.dll`, `D3d6Lib.dll` and `sft8lib.dll` each differ in exactly two places plus the relocations: (1) 5 bytes at the CRT entry (`D3d7Lib` `0x100142C3`: `mov eax,[...]` -> `jmp` into 35 bytes of padding at `0x1001B206`, a flag that skips the first `DLL_PROCESS_ATTACH`), (2) the DirectDraw import's DLL name `PATCH` -> `DDRAW` in `.rdata` (`D3d6Lib` also `DirectDrawCreat6` -> `DirectDrawCreate`). No other code changes: **nothing AI-related in the renderers.**

**Exes:** GOG's `SoulbringeVCnoeax.exe` imports `DirectDrawCreate`/`DirectDrawEnumerateA` from `PATCH.DLL` (3 `patch.dll` strings); UCyborg's (North American retail) imports them from `DDRAW.dll` and names `patch.dll` nowhere. The game logic of the two builds is the same (DEVLOG 2026-12-01, "The two builds narrowed down").

**So the fix is not code UCyborg wrote; it is GOG's `patch.dll` never being loaded.** With his exes and renderers no file imports `PATCH.DLL`, so its six pathfinding hooks in `ai.dll` (`SkipAiFix`, on by default) are never installed, and Allis walks the right path. This matches the 2026-12-01 test: Steam/GOG files with `SkipAiFix=2` (hooks off) also fixed Allis. The script-file difference UCyborg mentions is still unexamined (no retail data files here). For the Steam/GOG files the same effect comes from our own pass-through `patch.dll` (branch `compat-patch`), or `SkipAiFix=2` in `%APPDATA%\GOG\SoulBringer\Config.ini`; both leave the `ai.dll` crash that GOG's hooks partly hid (Madrigal, 2026-12-02), against which `SkipAiFix2=1` (GOG's catcher) helped.

**Test with DXWrapper (user, 17:57-18:06, session 27020):** `SkipAiFix=2` only, DXWrapper as shipped, new game: Allis takes the right path (down the road, into his house) and **no crash** through the first entry into Madrigal Town Square (the 2026-12-02 crash point under DDrawCompat), the Guard Captain and Madrigal Market; ~30,800 frames, clean exit, no Windows error record; DXWrapper's exception lines are start-up `KERNEL32` probes only. One session: KNOWN_CRASHES #1. `Config.ini` left in place for more play.

## 2026-12-03: `[Debug] PathfindingFix`: GOG's pathfinding hooks undone by the mod (experimental)

**User:** make the `SkipAiFix=2` result an experimental fix in the mod.

**How patch.dll installs them** (read): `patch.dll` is a static import of the GOG/Steam exe; its DllMain (`0x100023E0`, reason 1) calls `0x10001200`, which (unless `[Misc] SkipAiFix >= 2`, read into `0x1001BFF0`) does `LoadLibraryA("data\ai.dll")` and writes `E9 rel32` (5 bytes, `0x10005BD0`) at `ai.dll` + `0x32B09`, `0x32B0F`, `0x33332`, `0x37F80`, `0x173D7`, `0x3292C` to handlers at `patch.dll` + `0x1070`, `0x10A0`, `0x10C0`, `0x10F0`, `0x1110`, `0x1130`; then (unless `SkipAiFix2 >= 2`) the catcher at exe `0x589FEF`. So the hooks are in place before our renderer proxy loads.

**Built** `src/ai_fix.inc`, `[Debug] PathfindingFix` (default 0, experimental block of the shipped ini; Stock turns it off): at init, for the game exes, every site is checked first (GOG's jump to its handler at `patch.dll`'s base, or `ai.dll`'s original bytes; plus 1-3 tail bytes of the Steam/GOG `ai.dll`, SHA-256 `39ca26b8...`); only then are the hooked sites given `ai.dll`'s 5 bytes back; anything unknown = nothing changed, logged. GOG's jumps are put back on FreeLibrary (the renderer loads twice). The catcher (`SkipAiFix2`) is left alone. Log: `pathfinding fix:` lines. Test: `tests/ai/test_ai_fix.c` (original / hooked / mixed / wrong handler / foreign jump / no patch.dll / different tail; bytes against the game's `ai.dll`), replay test "pathfinding fix"; stock test lists it. Credit to UCyborg in the README.

## 2026-12-04: display mode switches under DXWrapper: proposal written

**User:** DXWrapper's closest settings to DDrawCompat's behaviour (native resolution, aspect ratio, window mode) don't really work; can we keep the monitor at its resolution ourselves? Write a proposal.

**Findings:** DDrawCompat v0.7.2 (source read on GitHub, `DDrawCompat/Win32/DisplayMode.cpp`, `Config/Settings/DisplayResolution.cpp`) hooks `ChangeDisplaySettingsExA`/`W`, records the requested mode as an emulated mode, swaps in `DisplayResolution` (default `desktop` = the registry mode) and reports the emulated mode back through `EnumDisplaySettings`/`GetSystemMetrics`/`GetMonitorInfo`/`GetDeviceCaps`; the picture is scaled at present, so the monitor never switches. GOG's `patch.dll` imports no `ChangeDisplaySettings` (USER32: `CreateWindowExA`, `ShowWindow`, `EnumDisplayMonitors`). Session 20076: DXWrapper created the exe's DirectDraw devices at 01:25:50, Soulbringer Modern loaded at 01:25:56, so the renderer proxy is too late for the intro. That run also made devices at 2560x1440 and 1920x1080 (unexplained).

**Proposal:** `docs/DISPLAY_MODE_PLAN.md`: an early module loaded by DXWrapper's `LoadCustomDllPath`; phase 0 logs every mode request and window change with its caller; then option A (DXWrapper window mode, window held at full screen, mode switches blocked) or option B (DDrawCompat's method ourselves, with the video scaled). Nothing built. ROADMAP "Wrapper evaluation" item added.

**Loading the module (same day):** the Ultimate ASI Loader (ThirteenAG, MIT; README read) was considered: it can be named `dinput.dll`, a name free in the game folder and imported directly by the exe (`DINPUT.DLL`), so it would load at start independently of `dxwrapper.ini` (none of `winmm`, `dinput`, `ddraw`, `dsound`, `version` is in Windows' KnownDLLs on the test PC); by default it starts plugins when the game's code starts running, before the intro's `DirectDrawCreate`. **User: DXWrapper stays the main wrapper** (it works well with Soulbringer and has caused no crashes). Decision: the module is an `.asi` (exports `InitializeASI`), loaded by DXWrapper's own `LoadPlugins`/`LoadCustomDllPath`; the Ultimate ASI Loader is only a fallback. Docs updated before any building (user): DISPLAY_MODE_PLAN 4.1/6/7, ROADMAP, CLAUDE.md, `third_party/dxwrapper/README.md`, README and CHANGELOG known issues.

## 2026-12-04: uncapped frame rate: routes noted, too big for now

**User:** could code loaded into the game (the `.asi` route) give an uncapped frame rate not tied to game logic? **Notes:** the loaders only get code into the process; the work is in what it does. The game runs logic once per drawn frame and some systems step a fixed amount per frame (hence the 60 FPS cap, now DXWrapper's `LimitPerFrameFPS=60`); the exe reads `timeGetTime` (57 call sites) and `GetTickCount` (82). Routes: (1) make every per-frame step time-based (find them all; any missed one runs too fast; AI/physics may behave differently at uneven steps); (2) interpolation (fixed 60 updates per second, blended frames between them): needs the main loop split into update and draw and the positions of everything that moves found in memory, i.e. engine patches in the exe, not the renderer (vertices arrive already projected); many weeks, no guarantee; (3) outside frame generation (e.g. Lossless Scaling) in a window or borderless window, game unchanged at 60; input delay and HUD smearing; drivers' frame generation generally needs newer APIs than Direct3D 9. **User:** interesting to tackle someday, too big a scope for now. ROADMAP 0.3 "Frame rate" updated (also: the cap is DXWrapper's now, not DDrawCompat's).

## 2026-12-04: ideas for early-loaded code documented

**User:** how does loading custom files through DXWrapper work, what does the Ultimate ASI Loader do, and what could it make possible for Soulbringer? Then: document the ideas. **Read in DXWrapper's source** (`Utils/Utils.cpp`, `Dllmain/Dllmain.cpp`, `Settings/Settings.h`/`.cpp`): `LoadCustomDllPath` is a list (each line adds one DLL, loaded in order with `LoadLibraryA`, a failure only logged); `LoadPlugins` loads every `.asi` from DXWrapper's folder (skipped with `LoadFromScriptsOnly`) and from `scripts\` and `plugins\` there, calling each one's `InitializeASI` export; both run in DXWrapper's `DLL_PROCESS_ATTACH`, i.e. at process start under the loader lock. **Written:** `docs/EARLY_MODULE_IDEAS.md` (ideas only, nothing planned; linked from ROADMAP "Later", DISPLAY_MODE_PLAN 4.6, CLAUDE.md).

## 2026-12-04: display module design (user)

**User:** the custom module should handle all of the monitor switching (DXWrapper's settings don't help); run the game windowed, borderless fullscreen or exclusive fullscreen; DXWrapper keeps the FPS cap and v-sync; the FMVs must not switch resolutions in any mode; the game runs at the resolution chosen in the launcher; the FMVs scaled up or down and centred at 4:3; Escape still skips them. Asked whether DXWrapper's DPI setting is affected: **no**: DXWrapper sets the process's DPI awareness (`ConfigureDpiAwareness=5`, per-monitor v2) at start; the module only reads sizes (real pixels under per-monitor v2) and sizes its window, never sets DPI awareness, and keeps the game's pixel size on `WM_DPICHANGED`.

**Design (DISPLAY_MODE_PLAN rewritten):** the module sits in front of DXWrapper on the DirectDraw side; every `SetDisplayMode` becomes an emulated mode, DXWrapper is only ever asked for the launcher's resolution (read from `data\devopt.ini` at start), so its Direct3D 9 device never changes size; the videos' 640x480 frames are drawn into a private surface and stretched into a centred 4:3 rectangle; the module owns the game window per mode (exclusive: at most one switch at start, when the launcher's resolution differs from the desktop's). Options A/B of the first version are superseded. Phases: 0 logging, 1 borderless + FMV scaling, 2 windowed and exclusive, 3 settings/installer/docs.

## 2026-12-04: display module phase 0 started (logging `.asi`)

**User:** start phase 0 (asked first which DXWrapper combinations were tried on 2026-12-04; not answered, so they stay unrecorded: DISPLAY_MODE_PLAN section 8). **Checked before building:** the test folder's `dxwrapper.ini` has `DdrawUseNativeResolution`, `DdrawMaintainAspectRatio`, `EnableWindowMode`, `FullscreenWindowMode`, `DdrawOverride*` all at 0, `LoadPlugins=0`; `data\devopt.ini` there reads as blank lines. **Imports read** (`llvm-readobj --coff-imports`): the exe takes `DirectDrawCreate`/`DirectDrawEnumerateA` from `PATCH.DLL`; `patch.dll` takes `DirectDrawCreate`, `DirectDrawCreateEx`, `DirectDrawEnumerateExA` from `DDRAW.dll` (DXWrapper's stub) and `CreateWindowExA`, `ShowWindow`, `EnumDisplayMonitors`, `GetMonitorInfoA`; **`BINKW32.DLL` imports `ChangeDisplaySettingsA`** (the video player can switch the monitor itself) plus `CreateWindowExA`/`DestroyWindow`; `D3d7Lib_orig.dll` takes `DirectDrawCreateEx`/`DirectDrawEnumerateExA` from `PATCH.dll` and `SetWindowPos`; `dxwrapper.dll` imports `ChangeDisplaySettingsA`/`ExA`/`ExW` and most window setters. **Design** (DISPLAY_MODE_PLAN 6.1): `sbm_display.asi` logs DirectDraw creation on both sides of GOG's `patch.dll` (import-table entries), the DirectDraw/surface calls through vtable entries, every module's window and display-settings calls through `user32` hot-patches, callers with two outer frames, and a 100 ms monitor-mode/foreground watcher.

**Built (same day):** `src/display/sbm_display.c` + `display_core.inc` (plain C), own import lists `src/display/kernel32.def`/`user32.def` (the main DLL's import table is unchanged), built by `build.sh` as `build/sbm_display.asi` (`-fno-omit-frame-pointer` for the caller chain). Self-pinned (`GetModuleHandleEx` PIN), so nothing it patches can outlive it. On only with `[Debug] DisplayLog=1` (new, shipped 0, in the replay test's list of log settings that ship 0) and not `Stock=1`, never in `Soulbringer.exe`. The loader is never called inside the module's lock (log writes and tables only), so a hook running in another DLL's `DllMain` cannot deadlock. **Hook forms found** (smoke test): `user32` exports appear as hot-patchable prologues, `jmp [slot]` thunks, or (in one run, `ChangeDisplaySettingsW`/`ExA`/`ExW`) `mov edi,edi; push ebp; mov ebp,esp` with no free bytes before; the module handles all three (slot re-pointed; 5-byte prologue moved to a trampoline) and chains onto an existing hot-patch or detour jump (DXWrapper logs "Installing display mode hooks" and "GDI & User32 hooks" at start); the form differed between runs of the same program, so each hook's log line has the original bytes. **Tests:** `tests/display/smoke.sh` (Windows: test program loads the module like DXWrapper, window calls, a `CDS_TEST` display change, a fake `IDirectDraw7` and surface through the hooked vtable entries; checks originals called with the right arguments and 16 log lines): ALL PASSED; `test_display_core.c` in the replay test (hook decisions, interface ids, call counts, DEVMODE A/W): replay ALL PASSED. **Deployed** to the test folder (SHA-1 `1869543B3503`): `scripts\sbm_display.asi`, `dxwrapper.ini` `LoadPlugins = 1` (previous file `dxwrapper.ini.bak-2026-12-04-display0`), `SoulbringerModern.ini` `DisplayLog=1`. **Next:** one in-game run by the user, then the log read for the phase 0 exit check. Seen in passing: DXWrapper's log of an earlier session has two "Utils::VectoredExceptionHandler Patched instruction with NOPs, continuing execution" lines (16:16:33); not looked into.

## 2026-12-04: display module phase 0: the in-game log read (exit check met)

**Session 21548** (16:37, 40 s, launcher at native 3840x2160; `..._21548_display.log` + DXWrapper's log): the module started from DXWrapper's `DllMain` before `BINKW32.DLL` and the renderers were loaded; the exe's first `DirectDrawCreate` came 172 ms later. DXWrapper had already hooked `CreateWindowExA`/`W`, `DestroyWindow` and `ChangeDisplaySettingsExA`/`ExW`; the module chained onto them. **GOG's `patch.dll` passes DirectDraw through** (no `Config.ini`): the exe and the renderer both get DXWrapper's objects. **Sequence:** the exe probes the 4 DirectDraw devices (one per monitor; DXWrapper makes an 8320x2160 probe device for each: this is where the odd device sizes came from), then `IDirectDraw2`, `SetCooperativeLevel` `0x53`, `SetDisplayMode` 640x480x16 (exe `+2A3E83`) during which **DXWrapper calls `ChangeDisplaySettingsExA` 640x480** (`dxwrapper.dll+181633`): first switch; primary + 1 back buffer 640x480x16; **the video loop (exe `+18B5C9`) locks the primary itself every frame** (25/s, Bink copies into it), no `Flip`; at the end the exe sets the window to `WS_POPUP` 3840x2160 and **`d3d9.dll` calls `ChangeDisplaySettingsExA(NULL)`** when DXWrapper's 640x480 device goes: second switch; the renderer then asks for 3840x2160 (no switch) and flips ~60/s. **Bink did not call `ChangeDisplaySettingsA`.** **`data\devopt.ini` is binary** (20 bytes: `1, 27, 0, 1, 1`; `LauncherConfig.ini` says `Device=13`, `GraphicsMode=39`), so it holds no resolution (plan 5.2 superseded). Plan section 6.2 has the table and what it means for phase 1 (private 640x480 primary for the video, presented scaled; target = desktop mode while the launcher is native). Also in DXWrapper's log: an access violation in our renderer proxy `D3d7Lib.dll+2368B` "patched with NOPs" by DXWrapper's exception handler (16:37:16.759), also present before the module (16:16:33): not the display module's; not looked into yet.

## 2026-12-04: display module phase 1 designed

**User:** design phase 1. **Written** (DISPLAY_MODE_PLAN 6.3, nothing built): **1a** emulates the video's mode on the one `IDirectDraw*` object that asks for a size other than the target (the saved Windows mode, 3840x2160; `devopt.ini` has none): `SetDisplayMode` goes to DXWrapper with the target size (no switch, as the renderer's request showed), `GetDisplayMode`/`GetSurfaceDesc` report 640x480, the primary's `Lock` is redirected to a private 640x480 off-screen surface (the video loop writes into the primary directly, 6.2) and its `Unlock` presents it with a stretching `Blt` into the centred 4:3 rectangle (4K: 2880x2160 at x 480), bars black; the first step measures whether DXWrapper's stretch is smooth and what it costs (CPU bilinear is too slow on one core). **1b** borderless: game window held at the monitor's rectangle, windowed presentation either by the module setting `Windowed=TRUE` at `IDirect3D9::CreateDevice`/`Reset` (recommended: independent of DXWrapper's ini) or DXWrapper's `EnableWindowMode`. Test switch `[Debug] FmvNoModeSwitch` (proposed, shipped 0 until `[Display] Mode` in phase 3), `Stock` turns it off, stock test to scan `src/display/`. **Open for the user:** the borderless route, the switch name, and what to do if DXWrapper's stretch is nearest-pixel.

**Decisions (user, same day):** borderless by the module setting Direct3D 9 `Windowed=TRUE` (route R, not DXWrapper's `EnableWindowMode`); test switch `[Debug] FmvNoModeSwitch`; a nearest-pixel stretch from DXWrapper is accepted for phase 1, smoothing later. Next: build 1a.

## 2026-12-04: DXWrapper "Patched instruction with NOPs" in our D3d7Lib.dll: IsBadReadPtr blinded by HandleExceptions=1

**Seen:** session 21548 (16:37), DXWrapper's log: at 16:37:16.759 an access violation in `KERNEL32.DLL` at `76D2015A`, then one in our `D3d7Lib.dll` at `7111368B` (base `710F0000`, RVA `0x2368B`), each "Patched instruction with NOPs, continuing execution". The launcher process (`dxwrapper-soulbringer.log`, 16:37:10.451) shows the same pattern: kernel32 `76D2015A`, then ours at `7185343E`, `7185347C`, `71853482`. Present since at least the 16:16 run; unrelated to the display module.

**Binary:** the deployed `D3d7Lib.dll` (2026-12-03 18:13, SHA-1 `3367f5d5…`) is not today's `build/D3d7Lib.dll` (`9611e4f5…`); it is the bf73b11-era build (the only `src/` change since is `ai_fix.inc` + 9 lines in `soulbringer_modern.c`). Disassembled the deployed file itself (`llvm-objdump`, ImageBase `0x10000000`); the import at `[0x100319E8]` is `IsBadReadPtr`.

**Cause (both processes): DXWrapper's own exception handler, switched on in the test folder.** The test folder's `dxwrapper.ini` (edited 16:32) has `HandleExceptions = 1`; the repo's `third_party/dxwrapper/dxwrapper.ini` ships `0`. `76D2015A` is `IsBadReadPtr+0x5A` (kernel32 base `76D10000` this boot, checked with a 32-bit `GetProcAddress`; `SysWOW64\kernel32.dll` at that offset: `movb (%eax),%cl`, the first-byte probe inside its `__try`). `IsBadReadPtr` works by letting that probe fault and catching it with SEH; a vectored handler runs **before** SEH, so DXWrapper sees the fault first, overwrites the probe with NOPs **in kernel32's code for the rest of the process**, and resumes. From then on `IsBadReadPtr` returns 0 ("readable") for every non-null range on one page, for every caller in the process (us; `D3d7Lib_orig.dll`, which imports `IsBadReadPtr`/`IsBadWritePtr`; `dxwrapper.dll`). Our `readable()` (`soulbringer_modern.c:185`) then lets the read through, it faults, and DXWrapper NOPs our instruction too.

- **Game, RVA `0x2368B`** = `fp_others` (`src/font_probe.inc:217`, `[Debug]` font probe, once at `EndTextureCreation`), the inlined `fp_slot` (`font_probe.inc:101`): `rec = [obj+0x1B54+4*slot]` passed `readable(rec, 0x64)`, then `w = *(DWORD*)rec` (`mov (%esi),%eax`, 2 bytes) faulted: some slot entry holds a non-null pointer to unmapped memory (a stale/freed record, past the last slot in use). Without the VEH, `IsBadReadPtr` returns TRUE and the slot is skipped, as designed. After the NOP, `eax` keeps `IsBadReadPtr`'s 0, so `w = 0` and the slot (and every later one in the loop) is skipped: the logged "114 in use, 3 format combinations" is the same in all 28 logs, so the output did not change here.
- **Launcher, RVAs `0x1343E/0x1347C/0x13482`** (base `71840000`, the only base that puts all three on loads) = the unload mode-table dump (`soulbringer_modern.c` ~1225–1233): `readable(EXE_RENDERER 0x35767D4, 4)`, `mov 0x35767D4,%esi`, `readable(dev, 0xB0)`, `mov 0x9C(%esi),%ebx`, `mov 0xAC(%esi),%edi`. `0x35767D4` is the game exe's global, not mapped in `Soulbringer.exe`. All three loads were NOP'd and the registers kept leftovers: the launcher logs show "renderer mode table: 0 modes at 0000005E / 0000004E / 0000007D" (garbage, harmless: count 0 stops the loop). Related, not a fault: the launcher log's "exe screen globals: width=-539369746 height=-637534209" reads exe addresses that happen to be mapped in the launcher.

**Is it a bug in our code?** Not in the shipped setup: the guards are right and never fault with `HandleExceptions = 0`. With `HandleExceptions = 1` it changes behaviour: (1) every `IsBadReadPtr` guard in the process, ours and the original renderer's, stops working after the first bad pointer; a later bad read in our hooks (font/texture code reading renderer records) would be NOP'd silently and run on with a stale register instead of being skipped, which can turn into wrong drawing or a crash far from the cause; (2) the NOP'd instructions stay NOPs, so e.g. `fp_others`'s width read is dead for the session. Ours are debug-path reads here, but `readable()` guards non-debug code too (`font_hd.inc`, `texture_dxt.inc`).

**Proposed fix (not made; user to decide):**
1. Keep `HandleExceptions = 0` in the test folder (the shipped value; the 16:32 change to 1 is the trigger). Worth a line in `third_party/dxwrapper/README.md`: it breaks `IsBadReadPtr` process-wide.
2. Make `readable()` fault-free: replace `IsBadReadPtr` with a `VirtualQuery` walk over `[p, p+n)` (each region `MEM_COMMIT`, protection readable — `PAGE_READONLY/READWRITE/WRITECOPY/EXECUTE_READ/EXECUTE_READWRITE/EXECUTE_WRITECOPY` — and not `PAGE_GUARD`/`PAGE_NOACCESS`). No exception is raised, so no VEH (DXWrapper's or any other) can see or patch it, and it is also safe against guard pages. Cost: one or two syscalls per check; `fp_others` calls it ~1000 times once per session, fine; if a hot path needs it, cache the last good region.
3. Skip the unload mode-table dump and "exe screen globals" when the process is not the game (the launcher already logs "widescreen: skipped for this process"; reuse that test).

## 2026-12-04: display module phase 1a built (FMV without a mode switch)

- Built as designed in DISPLAY_MODE_PLAN 6.3, recorded in 6.4: `[Debug] FmvNoModeSwitch=1` emulates any `SetDisplayMode` whose size differs from the monitor's saved mode (the exe's video object, 640x480x16): DXWrapper is asked for the target size (falls back to the game's size if it refuses), `GetDisplayMode`/`GetSurfaceDesc` report 640x480, the primary's `Lock` goes to a private 640x480 off-screen surface, and each `Unlock` `Blt`s it into the 4:3 rectangle (2880x2160 at x=480 on 4K) after one black fill. Presents are timed and the first 5 logged, with a summary on release.
- The module does nothing with `DisplayLog=0` and `FmvNoModeSwitch=0`, and nothing under `Stock=1`; without `DisplayLog` it only hooks DirectDraw (no log file, no `user32` hooks, no watcher).
- Tests: `display_core.inc` gains the 4:3 rectangle (`dc_fit43`, 32-bit unsigned maths: no C runtime for 64-bit division), `dc_emulate`, `dc_desc_emulate`; the smoke test drives a 640x480 video through a fake `IDirectDraw7`; the replay stock test now reads `src/display/` (`FmvNoModeSwitch` off under Stock, with a mutation check; `DisplayLog` recording only). `dist/SoulbringerModern.ini` gains `FmvNoModeSwitch=0`. Build, smoke test and replay pass.
- Deployed to the test folder (`scripts\sbm_display.asi`, SHA-1 6b862429f2e8), `SoulbringerModern.ini` `FmvNoModeSwitch=1`. Not yet run in game.
- User, 2026-12-04: the `HandleExceptions=1` access violation (entry above) is set aside for now; the user turned it on for testing and may keep it as a guardrail against crashes the game might have. It stays 1 in the test folder.
- **First in-game 1a runs (2026-12-04, processes 928 and 6016): pass.** The watcher logged no `monitor:` change from start to quit; `fmv: 640x480x16 emulated`, DXWrapper asked for 3840x2160 (no switch), the video locks redirected (`+2A14E2`, then `+18B5C9` each frame), 42 and 50 frames presented, 0 failed, about 7 ms per present on average (16.7 ms the first). The only mode calls left are DXWrapper's and `d3d9`'s for the mode the monitor is already in.
- **Seen by the user in the same run, not caused by 1a (as far as the logs show): the mouse is not confined to the game's monitor.** Dual monitors, the game on the primary (window 0,0 3840x2160), the other monitor to the left. Moving to the left or bottom edge in the journal highlights things on the other monitor; clicks there do nothing. The game draws its own cursor (clamped to its screen; hover events at x≈58) while the hidden Windows cursor keeps going onto the other monitor. Nobody calls `ClipCursor`; DXWrapper's `EnableCursorClip = 0` in the test folder. Next: try `EnableCursorClip = 1`; the lasting fix belongs to the display module (clip to the game window while it is in front, released on alt-tab; phase 1b).
- **Cursor fix chosen (user, 2026-12-04):** `EnableCursorClip = 1` fixed it in the test folder; it is now on by default in the bundled `third_party/dxwrapper/dxwrapper.ini` (header, README table, replay check) instead of a fix in the display module. Players with their own `dxwrapper.ini` keep theirs (install.bat never overwrites it).

## 2026-12-04: display module phase 1b built (borderless)

- Built as in DISPLAY_MODE_PLAN 6.5, behind the same `[Debug] FmvNoModeSwitch=1`: `d3d9.dll!Direct3DCreate9`/`Ex` hot-patched at start-up (DXWrapper loads d3d9 before its plugins); each `IDirect3D9` gets `CreateDevice` (and `CreateDeviceEx`) hooked in its vtable, each device `Reset` (and `ResetEx`). A fullscreen request becomes windowed (refresh 0, interval one unless default/immediate, Ex mode dropped); the device window loses border and caption and is placed over the adapter's monitor (`GetAdapterMonitor`, else the nearest monitor). Windowed requests (DXWrapper's probes) pass as they are. If Direct3D 9 refuses, the call is repeated exactly as DXWrapper asked (exclusive fullscreen) and logged.
- Tests: `dc_pp_windowed`, `dc_borderless_style`/`exstyle` in the core test; the smoke test drives a fake `IDirect3D9` and device (fullscreen -> windowed with the window covering the monitor, windowed untouched, refusal retried, `Reset`). Smoke and replay pass. The smoke program is not DPI aware, so it sees the 4K monitor as 2560x1440; the game is per-monitor aware through DXWrapper.
- Deployed to the test folder (`scripts\sbm_display.asi`, SHA-1 ca485075e31b). Not yet run in game.
- **First in-game 1b run (2026-12-04 17:28, process 11068): the log is clean.** `Direct3DCreate9`/`Ex` hot-patched; DXWrapper's 4 probe devices (8320x2160, already windowed) passed untouched; the video's device and the game's device (3840x2160 `X8R8G8B8`, swap discard, interval one) made windowed on monitor (0,0)-(3840,2160), both `00000000`; at exit `2 device(s) made windowed, 0 refused`. No `monitor:` change; `d3d9.dll`'s restore call (`ChangeDisplaySettingsExA(NULL)` when the video's device goes) is gone; DXWrapper still calls `ChangeDisplaySettingsExA` with the mode the monitor is already in at the video and at the menu (no switch). Video: 249 frames, 0 failed, 6.6 ms on average. One alt-tab (17:28:49 out, 17:29:01 back): no device lost, no `Reset`, nothing in DXWrapper's log but "filtering duplicate WM_ACTIVATEAPP". What it looked like (flash, alt-tab, smoothness) is the user's to report.
- **Found in that log, fixed:** each Direct3D 9 device has its own vtable on the heap (`086312DC`, `08671A5C`, ...), not one in `d3d9.dll`. A new device could get a released one's table address with fresh entries and keep an unhooked `Reset`; `d3_hook` now hooks such a table again, and holds 64 tables (was 16). Rebuilt, smoke and replay pass, redeployed (SHA-1 edab4900ad3d).

## 2026-12-04: the logo screen after the videos (display module, plan 6.6)

- **User, first 1b run:** after the videos the Soulbringer logo shows small in the top left corner for under a second, then black until the main menu; with `FmvNoModeSwitch=0` it fills the screen until the menu.
- **Cause (exe disassembly, `+18A10E`):** the exe draws the logo with GDI, `StretchBlt(GetDC(window), 0, 0, W, H, LoadImageA bitmap, ...)` at `+18A2C9`, W x H from its screen-size record (`[0x3673710]`), which holds the video's 640x480. With the real switch the monitor was then 640x480; with 1a it stays 4K, so the logo lands top left. Then the renderer's windowed device (1b) covers the window with black frames until the menu. Nothing of it goes through DirectDraw (the display log shows no Blt/Lock between the last video frame and the release).
- **Fix built:** the exe's `GDI32!StretchBlt` import hooked; a draw to (0,0) at the last emulated video size on a larger window is redrawn into the window's 4:3 rectangle (black bars, `HALFTONE` stretching) and the bitmap copied. While held, the game window's windowed devices get `Present` hooked: the back buffer is sampled (8x8 grid via `GetDC`), and while all black the logo is drawn into it; the first non-black frame ends the hold (60 s at most). Right after the renderer's device is made, the logo is presented once. Smoke and replay pass. Built SHA-1 7dacc792ea81; the launcher was running, so it was staged as `scripts\sbm_display.asi.new-logo`, then installed as `scripts\sbm_display.asi` once the launcher closed (SHA-1 checked). Not yet run in game.
- **First run of the logo fix (17:43, process 24256):** placed right (4:3), but gone at once (user: black until the menu). Log: `GetDC` on DXWrapper's back buffer fails ("the back buffer gives no DC"), and the hooked `IDirect3DDevice9::Present` was called 0 times all session (DXWrapper presents another way); the module's own extra `Present` after the renderer's device was made showed a black frame. The renderer's first `Flip` came 0.8 s after its device, 60 per second from then.
- **Second fix built:** the Direct3D 9 part is gone (no `Present` hook, no back-buffer drawing, no extra present). Instead the module opens its own topmost, click-through, never-activated window over the game window when the logo is drawn, painting the logo 4:3; raised again after DXWrapper makes the renderer's device; released at the first renderer `Flip` whose back buffer (8x8 grid via `Lock`) has anything drawn, or after 60 s. Smoke (overlay opened, released at the next `Flip`) and replay pass. Installed in the test folder (SHA-1 ba0ab8129d88). Not yet run in game.
- **Second run (17:49, process 8368):** overlay 1.8 s, released on the menu's first drawn frame (the renderer's first `Flip` was black); one flicker at the hand-over (user). Cause: the overlay went the moment the menu frame was handed to DXWrapper, before it was on screen.
- **Third fix built (user chose "logo in DXWrapper"):** from the renderer's first `Flip`, the logo is written into its back buffer (`Lock`; a 4:3 copy scaled once with GDI `HALFTONE` into a 32-bit DIB, bars black) while it is black and for at least the first 6 frames; the overlay closes after 3 such frames (the same picture is under it); then the game's first drawn frame takes over as an ordinary frame change. 16-bit or unlockable back buffers: overlay released as before. Smoke (fake 32-bit back buffer: logo written, overlay closed after 3, game after 6) and replay pass. Installed in the test folder (SHA-1 cea4488b5944). Not yet run in game.
- **Fourth fix built (user's idea: keep the logo until the menu is ready):** the logo now stays in place of the game's frames until the menu has stopped changing: each game frame is sampled on a 16 x 16 grid (a hash) before being overwritten, and the game takes over once 4 frames in a row sample alike, at most 1 s (60 frames) after its first drawn frame and never before 6 logo frames. The last run's log showed the menu drawn from frame 1 but stable only at frame 9, so frames 7-8 (a half-built menu) were the flicker. Smoke and replay pass. Installed in the test folder (SHA-1 156f83e9871c). Not yet run in game.
- **Fourth fix run (18:07): flicker still there.** The menu is complete from its first frame (the sampled picture and the UI fingerprint never change after it), so the hold changed nothing: hand-over at frame 7 as before. Remaining suspect: the overlay closed only 3 logo frames (about 35 ms) after the first one was written, before the compositor showed it. **Fifth fix:** overlay closed after 12 logo frames (about 200 ms), logo kept for at least 18. Smoke (20 Flips) and replay pass. Installed (SHA-1 706c21d2e19d). Not yet run in game.
- **Fourth and fifth fixes reverted (user, 2026-12-04):** the flicker is a minor nitpick; the main menu should appear at once with its music, so the logo is not held longer. Back to the third fix (overlay closed after 3 logo frames, game takes over at its first drawn frame after 6). Smoke and replay pass. Installed (SHA-1 5a0fe1887b5a). Logo work closed unless the user asks.
- **Logo memory freed (user, 2026-12-04):** our two copies of the logo (about 26 MB at 4K) are freed at the first renderer `Flip` after the game's frames take over and the overlay window is gone (they had been kept until exit). Smoke (now handles the overlay's messages and checks the freed line and exit summary) and replay pass. Installed (SHA-1 180324863f49). Run 18:22 (process 12012): takeover 1891 ms after the logo, copies freed 17 ms later (about 25215 KB), exit summary `logo shown, released and freed`, both devices windowed, 0 refused.
- **Video memory checked (user's question, 2026-12-04):** nothing to add. The module's only allocation for the videos is the private 640x480 surface S; it is released with the game's primary, and at the latest with the video's DirectDraw object (which takes its surfaces with it); both lines are in the 18:22 log before the menu. Bink's buffers and the DirectDraw object are the game's own, freed by it as in the original. Plan 6.4 updated. **Phase 1 status:** working in game, still behind `[Debug] FmvNoModeSwitch=1`; next is phase 2.
- **Phase 2 designed (plan 6.7):** 2a a logged run with the launcher at 1920 x 1080 (no build: what DXWrapper does with the renderer's request, whether `devopt.ini` follows the launcher's choice, the mouse); 2b borderless below native (DXWrapper's `ChangeDisplaySettingsEx` answered without a switch, the game window kept over the monitor, `Present` into a centred rectangle of the launcher's aspect); 2c windowed (client = launcher size, scaled down if it does not fit); 2d exclusive (devices left exclusive, videos still emulated, one switch at the renderer only if the sizes differ, no logo overlay). Test switch `[Debug] DisplayMode` 0/1/2. User's decisions: W1 the last session's size remembered, W2 black bars, W3 fixed window, W4 `[Debug] DisplayMode` 0/1/2. Next: the user's 2a run (launcher at 1920 x 1080, current build).

## 2026-12-04: display module phase 2a run and 2b build (plan 6.8)

- **2a run (20:45, process 26848; launcher at 1920 x 1080, current build `180324863f49`):** videos and logo fine (user); at the main menu the picture sat in the top left quarter of the monitor. No `monitor:` change: the 1a code had taken the renderer's `SetDisplayMode 1920x1080x32` (renderer `IDirectDraw7` `038E1050`) for a video mode, emulated it and asked DXWrapper for 3840x2160, so the device was 4K and the renderer drew 1080p into its corner. DXWrapper's one `ChangeDisplaySettingsExA` (`dxwrapper.dll+181633`) asked for the monitor's own 3840x2160x32 144 Hz; its window calls (`SetWindowPlacement` `+19915`, `SetWindowPos` `+19A51`, `+129CF9`, `+19058`) size the window to its mode.
- `data\devopt.ini` unchanged (`1, 27, 0, 1, 1`, last written 2026-12-02): the launcher's resolution is not there; W1 (remembered window size) stands.
- Mouse: the menu cursor comes from DirectInput movement too (`os+di` clicks, game and Windows cursor 16 px apart, picture unscaled).
- User's question: the frame captures (`AutoCapture`) are text dumps of draw calls, 4 in this run at `screen 1920 x 1080`; image screenshots only with F11, which saves the game's own frame, not what the monitor shows.
- **2b built** (plan 6.8; `FmvNoModeSwitch=1`, borderless): the renderer's DirectDraw objects (recorded at `DirectDrawCreateEx` from the renderer) are never emulated; below the monitor's size their mode goes to DXWrapper as asked (`below native:` line). `ChangeDisplaySettings(Ex)A/W` with another width/height answered "done" without the call (`held`; `dc_cds_hold`). While below native, window sizes for the device's window (`SetWindowPos`, `MoveWindow`, `SetWindowPlacement`) are replaced by the monitor's rectangle. Same aspect: Direct3D 9 stretches the back buffer over the window itself; another aspect: device `Present` (slot 17) hooked with the centred rectangle (`dc_fit_aspect`) and GDI black bars, which only works if DXWrapper calls the device's `Present` (it did not in the 6.6 logs; exit line counts presents). These hooks are installed whenever `FmvNoModeSwitch=1`.
- Tests: core test gains `dc_fit_aspect` (7 pairs) and `dc_cds_hold`; smoke test gains a fake renderer `IDirectDraw7` at 1024x768x32, a held `ChangeDisplaySettingsExA` (with `CDS_TEST`, harmless if not held), the window kept over the monitor, the `Present` rectangle and the switch back. `sh tests/display/smoke.sh` and `CC=clang python tests/replay/replay.py`: ALL PASSED. Installed to the test folder's `scripts\` (no game running; SHA-1 `6193f276632b` both sides). Not yet run in game.
- **2b runs (21:00, 21:02 (16 min), 21:18; processes 2612, 24492, 27272; launcher at 1920 x 1080): pass.** User: looked pretty good, alt-tab fine, cursor lined up reasonably well. Each log: the renderer's 1080p passed, DXWrapper's `ChangeDisplaySettingsExA 1920x1080x32 144 Hz` held, its `SetWindowPlacement`/`SetWindowPos` at 1920x1080 kept over the monitor, the device created at `1920x1080` and made windowed over (0,0)-(3840,2160), no monitor change, 0 refused. `0 present(s)` at exit: `IDirect3DDevice9::Present` is not how DXWrapper presents (as in 6.6), so the black bars for another aspect need another hook later. The Windows cursor stays within a few pixels of the game's DirectInput cursor in 1080p units (clipped to a 1920 x 1080 area, probably DXWrapper's `EnableCursorClip` using the mode's size); harmless. Native start after 2b not done. Next: 2c windowed.
- **Native after 2b (21:27, process 27576): pass** (user: working fine). The renderer asked for 3840x2160 (passed, nothing held), both devices made windowed, logo shown and freed, no monitor change; exit line `below native: not used`.

## 2026-12-04: display module phase 2c built (windowed; plan 6.8)

- `[Debug] DisplayMode` (W4; read only with `FmvNoModeSwitch=1`; shipped 0; Stock: follows FmvNoModeSwitch): 0 borderless, 1 windowed, 2 exclusive (not built: logged, borderless).
- Windowed: each device made windowed gets a fixed window (`dc_windowed_style`: caption, system menu, minimise; no sizing frame or maximise), placed by `dc_window_place` (client = the picture's size, centred in the work area; too big: the largest of the same aspect that fits); frame from `AdjustWindowRectExForDpi`. W1: before the renderer asks, the picture size comes from `SoulbringerModern\window_size.txt` (else 4:3, two thirds of the work area's height), and the videos' emulated mode is drawn at that client size (DXWrapper asked for it, its display change held). The renderer's size is passed through, the window follows it, and the file is rewritten when it changes. Window calls of the game window with another size are put back to the window's place; same-size calls pass (moving). The logo overlay now covers the client area only. `ClipCursor`/`SetCursorPos` logged with callers.
- Tests: core (`dc_windowed_style`, `dc_window_place`, `dc_parse_size`, `dc_window_default`); smoke runs twice (borderless, then `DisplayMode=1` with a remembered 800x600). Smoke and replay ALL PASSED (the Stock test first caught `DisplayMode` unclassified, as designed). Installed (SHA-1 `afbbcfd57111`); test folder `SoulbringerModern.ini` gains `DisplayMode=1`. Not yet run in game.
- **First 2c runs (21:40, 21:42, 21:44, 21:44; processes 26632, 25948, 20832, 24124). User: the video stretched without bars, the logo shown briefly then black until the menu, the title bar's minimise/close buttons hard to reach.** Causes from the logs:
  - **Video and logo:** after the first run saved `3840x2160` (launcher at 4K), the window's client was 3662x2060 (scaled into the work area), and 1a asked DXWrapper for a 3662x2060 mode: refused (`80004001`, not a mode of the monitor), so the game's own 640x480 went through; the 640x480 device was stretched over the 16:9 client by Direct3D 9 (no bars), and with no emulated size the logo hook never fired (`logo never drawn`): the exe's GDI logo was covered by the device's black frames. The first run (remembered 1080p: client 1920x1080, a real mode) had bars and the logo. Fix direction: ask DXWrapper for a real mode (the monitor's), place the 4:3 rectangle by the window's aspect.
  - **Cursor:** the game calls `SetCursorPos` (exe `+29E7F3`, over a million calls a minute) with its own cursor's position as screen coordinates (no window offset), and DXWrapper's `EnableCursorClip` clips with rectangles built from the mode size at the screen's origin or the window's old size (`(0,0)-(1920,1080)`, `(86,0)-(2006,1080)`, then the whole window `(86,0)-(3754,2100)`). Both pull the Windows cursor away from the title bar; in borderless (window = screen at 0,0) neither showed. In 2b the `(0,0)-(1920,1080)` clip is why the Windows cursor matched the game's 1080p cursor.
  - Also seen: in the 21:40 run the logo overlay was placed at `(0,0)-(1920,1080)` while the window was at (957,490).
- **Fixes built (user's decision: the cursor locked in the window while playing):** the video asked at the monitor's own mode, its 4:3 rectangle computed in the client area and mapped into the back buffer (`dc_map_rect`), which also brings the logo back; `SetWindowLong(GWL_STYLE)` on the game window kept windowed (the exe sets `WS_POPUP` at `+18A1AB` for the logo); the Windows cursor clipped to the client area while the game is in front (keeper thread every 100 ms; DXWrapper's `ClipCursor` rectangles replaced), freed otherwise; the exe's `SetCursorPos` mapped into the client area (`dc_cursor_to_screen`), ignored when the game is not in front; the watcher logs the game window's real place and style (`window:` lines). Smoke (both modes) and replay ALL PASSED. Installed (SHA-1 `78f0fb28d1ee`); `window_size.txt` kept at 3840x2160 to repeat the failing case.
- **Second 2c runs (21:54 (3 min), 21:58, 21:59; processes 25484, 27032, 25860; build `78f0fb28d1ee`, remembered 3840x2160: window (86,0)-(3754,2100), client 3662x2060).** Logs: the video asked at 3840x2160 (accepted) and drawn 4:3 at (480,0)-(3359,2160) of the back buffer, i.e. 4:3 in the client; the exe's `WS_POPUP` and DXWrapper's style changes kept windowed; the logo redrawn 4:3 and held until the menu's first frame; the cursor locked in the client area while in front and freed at every alt-tab (DXWrapper's clips replaced 8-15 times, about 2 million game `SetCursorPos` mapped per run). No monitor change. **One defect found:** while the videos play, about 0.1 s after the video device is made, the game window moves to (-3,-37)-(3665,2063) so its client sits at the screen's (0,0) and the title bar is above the screen, until the renderer's device puts it back at (86,0) (each run). No hooked call does it (the last logged ones are the exe's `SetWindowPos` at (86,0) with the window's own size and a `SWP_NOMOVE|NOSIZE` one): probably DXWrapper's window procedure (it subclasses the game window) moving a window it believes fullscreen during `WM_WINDOWPOSCHANGING` or activation. The earlier logo overlay at (0,0) had the same cause.
  - Confirmed from the 21:59 log: the exe's `SetWindowPos` at (86,0) with the window's own size and `SWP_SHOWWINDOW` (12.664) passed our hook unchanged, and 70 ms later the window was at (-3,-37): the position was changed inside the window's message handling. Also (user): the minimise/close buttons still out of reach, because a click on the title bar to come back makes the game the foreground window and the lock clipped the cursor at once.
- **Fixes built:** the game window's procedure wrapped once (over DXWrapper's); `WM_WINDOWPOSCHANGING` put back to the window's place after the earlier procedures, `WM_WINDOWPOSCHANGED` checked (moved back once if still elsewhere); the player's drags between `WM_ENTERSIZEMOVE` and `WM_EXITSIZEMOVE` pass and become the window's place for the session; minimised windows left alone. The cursor lock now ends when the game has been out of front for 0.3 s and starts again only at a left click inside the client area (`GetAsyncKeyState` + `GetCursorPos` every 15 ms); while free, the game's `SetCursorPos` is ignored and DXWrapper's clips are replaced by none. Smoke (a program's move put back, a drag kept, a later move put back to the dragged place) and replay ALL PASSED. Installed SHA-1 `cb9765784e91`.
- **Third 2c run (22:15, process 17340; user: much better).** The move to (-3,-37) caught twice during the videos and put back (`flags 0040`); the Windows key freed the cursor at once (22:15:39), it stayed free while the game was back in front until a click in the picture (22:15:44; two such clicks in the run). The user still could not use the title bar: the Windows pointer disappears over it, also with `EnableCursorClip = 0` in the test folder's `dxwrapper.ini` (the user's test, left so). Cause: the game hides the Windows pointer (`ShowCursor` display count of its thread) and draws its own in the picture; the count applies over the whole window, frame included.
- **Fix built:** the wrapped window procedure answers `WM_SETCURSOR` for any hit test except `HTCLIENT` (window not minimised) by raising the game thread's display count to exactly 0 and setting the arrow; at the next `HTCLIENT` it lowers the count by as much as it raised it. Smoke checks both directions; smoke and replay ALL PASSED. Installed SHA-1 `c53bff7671ed`.
- **Fourth 2c run (22:24, process 6016; user: a little better, minimise works).** Restoring put the window on the second monitor: at the restore DXWrapper's procedure asked for (-3,-37) 3846x2186 and we put it back at (-2492,314)-(-69,1714), because `win_place` took the monitor nearest the window, which still sat at its minimised place (-32000,-32000), i.e. the leftmost monitor. The exit line's pointer count was 0: the game's display count was not negative (the game blanks the pointer in its own `WM_SETCURSOR`, which ours answers first with the arrow), so the count was never raised.
- **Fix built:** the monitor the window was last on (not minimised) is remembered and used while the window is minimised or at -32000,-32000; the pointer counter counts each arrival on the frame. Smoke: minimise and restore come back at the player's place. Smoke and replay ALL PASSED. Installed SHA-1 `c179b7306432`.
- **Fifth 2c runs (22:28, process 21452; 22:29, process 19460): pass.** Minimised at 22:28:47 and restored at 22:28:49 back at (86,0) on the main monitor; cursor freed at alt-tab, locked again by a click in the picture; the pointer shown over the frame; the 22:29 run closed with the close button. Dragging the window not yet tried.
- **Drag run (22:32, process 2468; launcher at 1024x768).** The window went wonky while dragged (user): at 22:33:20 it was at (-3,-37) (client at 0,0), and `the player moved the window to -3,-37` was recorded. DXWrapper's procedure snaps the window during the drag as well, and ours did not touch drags. **Fix built:** during a drag the proposed place (`WM_WINDOWPOSCHANGING` x/y/cx/cy, `WM_MOVING`/`WM_SIZING` rectangle) is saved before the earlier procedures and given back after them. Smoke gained a stand-in for DXWrapper's snapping procedure under ours. Smoke and replay ALL PASSED. Installed SHA-1 `bcbb8bf82050`. `window_size.txt` is now 1024x768 (the user's launcher setting).
- **Runs 22:37-22:39 (processes 21916, 11688, 24712).** Drag passed (DXWrapper's snaps to -3,-37 given back on every step). The user reported the videos not following the requested size: with the launcher changed to 1680x1050 and then 3840x2160, each start's videos played in the previous start's window (W1, by design), the window resized at the renderer's request. **Finding:** the GOG launcher keeps its choice in `%APPDATA%\GOG\SoulBringer\LauncherConfig.ini` (`Device=13`, `GraphicsMode`), an index into the renderer's mode list; the launcher's `OpenMode` test call in our renderer log carries it (0x18, 0x1E, 0x27). Pairs from the logs: 24 = 1024x768, 30 = 1680x1050, 39 = 3840x2160; Windows' mode list (32 bpp: 640x480, 720x480, 800x600, 1024x768, 1280x720, ...) does not give these positions in any simple order. **Built (user's decision):** the module learns index -> size (`SoulbringerModern\window_modes.txt`) and uses a learned size before the videos; else W1. Core and smoke tests (two windowed starts with a stand-in LauncherConfig.ini); Stock test lists `[Launcher] Device/GraphicsMode`. Smoke and replay ALL PASSED. Installed SHA-1 `f0353510b72d`; test folder `window_modes.txt` seeded with the three pairs.
- **Learning run (22:49-22:50, four starts).** 39 -> 3840x2160 used before the videos; 33 = 1920x1440, 28 = 1600x900, 32 = 1920x1080 learned on their first starts. The user: a bit better, continue with the plan.
- **2d built (exclusive fullscreen, `DisplayMode=2`).** `bl_create`/`bl_reset` leave fullscreen devices alone in mode 2; `cds_held` holds nothing in mode 2; `rdd_mode` logs the renderer's request and lets it through; the logo's overlay window is not opened in mode 2 (its redraw and the frames pipeline stay); init no longer falls back to borderless for 2. Smoke gained an exclusive run. Smoke (three modes) and replay ALL PASSED. Installed SHA-1 `9602d2517487`; test folder `DisplayMode=2`.
- **Ini descriptions (user's request, for testing across the modes):** the display block of the shipped ini (`DisplayLog`, `FmvNoModeSwitch`, `DisplayMode`) rewritten with a heading and a description of each mode (what is shown, monitor switches, mouse, the remembered-size files); the same text added above the three keys in the test folder's `SoulbringerModern.ini` (values unchanged: 1, 1, 2). Replay ALL PASSED.
- **2d runs (23:04-23:10, launcher at 3840x2160).** 23:04 (pid 15324) clean: videos 4:3, no monitor switch, menu and game fill the screen. 23:05 (pid 20428): the first alt-tab and return fine, the second return ended the game: DXWrapper "Reset failed because device is still lost!", an access violation in `dxwrapper.dll` caught by `HandleExceptions=1`, a message box, quit (KNOWN_CRASHES #3). The user asked whether DirectInput 8 was involved and turned off every DirectInput 8 key in the test folder's `dxwrapper.ini`; 23:09 (pid 27236) ended the same way at the second return: #3 is not DirectInput. 1920x1080 exclusive not run yet.
- **Crash #4 recorded:** `dinput8.dll+0x20DD9` `c0000005` at quit, 7 times today in the Windows event log (pids 1964, 18292, 19988, 12012, 27272, 24240, 14072; the last the 23:03 borderless run), out of about 58 display runs; the test folder had `Dinputto8=1` and `EnableDinput8Wrapper=1` (shipped 0). Untested with those off (the next run ended through #3). Nothing fixed (fixes only when asked).
- **Exclusive stays DXWrapper's (user, agreeing):** our module owns borderless and windowed; in exclusive it only keeps the videos from switching the monitor. To tell whether #3 is DXWrapper's own, the test folder now has `FmvNoModeSwitch=0` (module logs only); the user alt-tabs twice.
- **Test without our module (23:17, process 27116, `FmvNoModeSwitch=0`):** one alt-tab out and back fine, quit without an error; a second start (23:18, process 16784) quit from the menu after 16 s. No second alt-tab in the logs, so #3 is not settled for DXWrapper alone. Both quits clean with DirectInput 8 off (no `dinput8.dll` event).
- **Decision (user): exclusive fullscreen is DXWrapper's alone; our fix only for borderless and windowed.** `DisplayMode=2` now sets `g_fmv=0` (`g_native`): the module only logs and says so (`exclusive: DisplayMode 2: exclusive fullscreen is DXWrapper's own; the module changes nothing (logging only)`). Removed the 2d paths (`g_exDevices`, the renderer's exclusive log, the logo-overlay skip, the `g_mode != 2` exceptions in `bl_create`/`bl_reset`/`cds_held`, the exclusive exit line). Smoke's exclusive run now checks that the 640x480 request passes untouched and nothing is changed. Shipped and test ini: mode 2 described as DXWrapper's own. Smoke and replay ALL PASSED; installed SHA-1 `46f524a78952` (was `9602d2517487`); test folder `FmvNoModeSwitch=1` again, `DisplayMode=2` kept.
- **Phase 3a, the setting (user: clean up the ini; borderless the default).** `[Display] Mode` = `borderless` (default, also when left out or unknown, the latter logged) / `windowed` / `exclusive` (module passive), read with `GetPrivateProfileStringA` (added to `src/display/kernel32.def`); `[Debug] FmvNoModeSwitch` and `DisplayMode` removed from the module, both inis and the tests. Shipped and test ini: the `Mode` description under `[Display]`, the `[Debug]` display block cut to `DisplayLog`. Smoke: four runs (default borderless, windowed, `Mode=Exclusive`, unknown value; test-only `[Smoke] Run` key for the test program). Replay Stock test: `[Display] Mode` classified as off where read. Smoke and replay ALL PASSED; installed SHA-1 `82e682f08278`; test folder `Mode=borderless`, `DisplayLog=1`.
- **Phase 3b, shipped (user: proceed).** `make_release.sh` packs the module (`SoulbringerModern\sbm_display.asi`); `install.bat` `:install_display` copies it to `scripts\` and, in a `dxwrapper.ini` an earlier install put there (marker), sets `LoadPlugins = 1` (PowerShell one-key replace, `findstr` check); a player's own ini only gets a NOTE. `uninstall.bat` removes the module (and an empty `scripts`). Shipped `dxwrapper.ini` `LoadPlugins = 1`. README, `README.txt`, CHANGELOG, DXWrapper README updated; replay's bundle test checks all of it. A test package in `build/release_test/` (the beta.4 zip untouched) and five installer dry runs in scratch folders behaved as intended (plan 6.10). Smoke and replay ALL PASSED.
- **Pushed** as `574af2e` (+ `37cd2db` handoff). **Settings reference (user's request):** `dist/SETTINGS.txt`, packed into the zip root by `make_release.sh` (CRLF) and named in `README.txt`: before playing (launcher, Windows, install options), every `SoulbringerModern.ini` setting with default and recommendation (text and cursor size suggestions for 1440p/1080p marked as untested starting points), the `dxwrapper.ini` keys set for Soulbringer (which are required), troubleshooting order. Replay's bundle test checks it is packed and that its defaults equal the shipped `SoulbringerModern.ini` (22 keys) and `dxwrapper.ini` (7 keys). Replay ALL PASSED; test package checked (CRLF, in the zip).
- **2026-12-05: `PathfindingFix` moved to a new `[Fixes]` section (user):** fixes for bugs in the game itself, between `[Textures]` and `[Debug]`; the key stays experimental and says so (not yet tested through a whole playthrough). `soulbringer_modern.c` reads `[Fixes] PathfindingFix`, with `[Debug] PathfindingFix` as its default (older settings files keep working). Shipped and test-folder ini moved (test folder keeps 1), `SETTINGS.txt` and `README.txt` got a `[Fixes]` entry, README, CHANGELOG (Changes), ROADMAP, CLAUDE.md. Stock test classifies both keys. Replay ALL PASSED (stock, pathfinding fix, bundle with the sheet's defaults). `D3d7Lib.dll` SHA-1 `2fd43d009f38` installed in the test folder (root and `data\Stealth\Render`; was `3367f5d548c0` from 2026-12-03).
- **2026-12-05: `HideSpaceQuads` moved to `[Fixes]` too (user; it fixes the game's own thin lines above wrapped text, confirmed in game 2026-12-01; `ConversationPortraitHold` offered too and left in `[Debug]`, its cause unconfirmed).** Read from `[Fixes]` with `[Debug]` as the fallback default (still 1); shipped and test ini, `SETTINGS.txt` (its `[Fixes]` entry and the troubleshooting order), `README.txt`, CHANGELOG, harness and replay comments; Stock test classifies both keys. Replay ALL PASSED (space quads, stock). `D3d7Lib.dll` SHA-1 `00b26a58e1ed` installed in the test folder (both places).
- **2026-12-05: 0.2.0-beta.5** (user: commit, push, tag, bump): `SBM_VERSION` 0.2.0-beta.5, CHANGELOG items since beta.4 marked *(beta.5)*, `docs/release-notes/0.2.0-beta.5.md`, README and ROADMAP. `make_release.sh` packed `release/SoulbringerModern-0.2.0-beta.5.zip` (40 files, with `SETTINGS.txt` and `SoulbringerModern/sbm_display.asi`; copied to `soulbringer-github\`); smoke and replay ALL PASSED. Tag `v0.2.0-beta.5` pushed: GitHub Actions makes the draft release for the user to publish.
