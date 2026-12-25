# Moving Soulbringer Modern to the DX6 renderer

> **On hold (user, 2026-12-02 late).** The DX7 crashes this plan answers were all seen under DDrawCompat, now treated as their cause; without a wrapper (Windows 7 compatibility mode) DX7 did not crash. Kept for reference; see docs/ROADMAP.md, "Wrapper evaluation".

Plan written 2026-12-02 (user's decision: "Skip, plan DX6 move", after the renderer comparison). Nothing built yet. Living plan: update the phase table after every step.

## 1. Why

- **DX7 mode crashes, DX6 mode does not.** `ai.dll` + `0x32B54` (docs/KNOWN_CRASHES.md #1) has crashed every DX7 playthrough: with and without Soulbringer Modern, with and without HD textures and widescreen, with GOG's AI settings changed, in the clean Steam install, and on the user's laptop (UCyborg's exes, dgVoodoo2, no `patch.dll`). DX6 ran 18 minutes with no access violation of any kind (renderlog session 27124) and is the mode the user's laptop and GOG's forums use.
- **The game talks to both renderers the same way** (renderlog comparison, DEVLOG 2026-12-02): the same functions, the same game callers, the same frame rate and v-sync in `EndScene`, the same memory. The crash reads a garbage node-table entry (`0x0000AAB9`), which points at memory being overwritten while the DX7 renderer runs, not at different game logic. Not proven; the user chose not to chase it further.
- **Not covered by the move:** the Allis path in the intro (GOG's pathfinding hooks, `SkipAiFix`; wrong in DX6 too).

## 2. What DX6 is, and how it differs from DX7

| | DX7 (`D3d7Lib.dll`) | DX6 (`D3d6Lib.dll`) |
|---|---|---|
| Exports | 76 | 54 (no lights, vertex/index buffers, transforms, `AddPrim`; C++ names `?AddTriStripToOrderTable@@...`, `?BufferLock@@...`, `?BufferUnLock@@...`; `SetBackGroundColour`) |
| Used by the game | ~35, all present in DX6 too | the same |
| Direct3D | `IDirectDraw7`, `IDirectDrawSurface7`, `IDirect3DDevice7` (`DirectDrawCreateEx`) | `DirectDrawCreate` → `IDirectDraw4`, `IDirectDrawSurface4`, `IDirect3D3`, `IDirect3DDevice3` (DDrawCompat log), textures through `IDirect3DTexture2` |
| Drawing | deferred: `AddTri` returns a pointer into a bucket buffer, `CommitTri` only adds to the bucket's count, `RenderAllBuffers`/`EndScene` draw | the same (`CommitTri` `0x10007E40` adds to the count at `[obj + 0x397C + 4*bucket]`), with argument checks |
| Argument checks | almost none (`AddTri` indexes `[slots + 0x140 + 4*material]` unchecked) | every `Add*`/`Commit*` checks bucket ≥ 0, material −1..0x100, count ≥ 0; a failed check writes a log and stops at `int3` (none fired in session 27124) |
| Presenting | inside `EndScene` (`FlipScene` never called) | the same |
| Texture manager | object `[0x100786D4]`; records `obj + 0x1B54 + 4*slot`; video-memory cache `obj + 0x1F54`; `CreateTexture` `0x1000E930`; format table `orig + 0x2060C`; device `orig + 0x21FC8` | object `[0x10022B90]`; `CreateTexture` → method `0x1000A310`, `OverWriteTexture` → `0x1000AE90`, `EndTextureCreation` → `0x1000A9B0`, `BeginTextureCreation` → `0x1000A2E0`; same design by all appearances (same engine source), offsets to map |
| Material/slot limit | none checked | 0x100 (slots 0..0xFF): our slots `0xF0`-`0xF2` fit |
| Launcher | `Device=` is a 1-based position in one list filled by each renderer's `Detect` in probe order (DX6 adds 4 devices, DX7 8); the player must pick a DX6 entry | |

Both renderers are the same engine build (Stealth II, April 2000) and the game side is identical, so the move is a **port of the renderer-facing part of the mod**, not a rewrite.

## 3. Architecture: one source, two proxies

- `build.sh` builds the same source twice: **`D3d7Lib.dll`** (76 exports, forwards to `D3d7Lib_orig.dll`) and **`D3d6Lib.dll`** (54 exports, forwards to `D3d6Lib_orig.dll`). `gen_stubs.py` takes the export list per target (as `tools/renderlog/gen.py` already does); code that uses `IDX_<name>` for functions DX6 lacks is compiled only for DX7.
- **A renderer adapter** (`src/renderer_d3d7.inc`, `src/renderer_d3d6.inc`, one included per target) holds everything that reads the original renderer's internals, behind a few calls: the slot record of a texture (size, surface size, bytes per pixel, format codes), its surface, the cached video copy and how to refresh it (`IDirect3DDevice7::Load` vs `IDirect3DTexture2::Load`), the device (caps, texture limits), the format table, and the renderer-build byte checks. Today these live in `font_hd.inc`, `texture_hd.inc`, `texture_dxt.inc`, `texture_log.inc`, `eax_notice.inc`, `font_probe.inc` (offsets `0x1B54`, `0x1F54`, `+0x54`, `+0x60`, `orig+0x21FC8`, `orig+0x2060C`).
- **Everything else is shared unchanged:** the exe patches, `ui_layout.inc`, `hover_log.inc`, `dinput_mouse.inc`, `text_*.inc`, `font_places.inc`, `font_pages.inc` (plain C), the settings, the logs, the offline tests.
- **Install:** `install.bat` installs both proxies (originals kept as `*_orig.dll`, both renderer places); README: pick a DX6 device in the launcher. DX7 stays buildable for comparison but is marked "not recommended: crashes" (KNOWN_CRASHES #1).

## 4. Every feature, by how it ports

**A. Unchanged (the game's own code, DirectInput, other DLLs).** Only needs the DX6 build and a test.
- Widescreen (Hor+ projection patch at `0x4DC5CD`), aspect-cap maths
- Text enlargement (text hook: font metrics, add glyph, spacing setter, auto-fit, copyright position, save-list date), text sizes by category, per-place fonts
- HUD clicks and tooltips (`HudMouse`, DirectInput vtable)
- EAX through DSOAL (only its on-screen message is class C)
- Settings, `Stock`, installer logic, debug log, hover log, F9/F11 captures, replay tests

**B. Vertex re-layout (the game's vertices before the renderer draws them).** Works on the pointers `AddTri` returns and on deferred drawing, both confirmed in DX6; the logic is shared.
- 4:3 menus, HUD layouts, aspect-cap black bars, cursor size, UI 3D models in the 4:3 area
- Conversation and street-talk portraits, quest message, tooltips, space-quad hiding
- To check: the proxy's own draws through `g_fn[IDX_AddTri]` / `CommitTri` (black bars), material numbers ≤ 0x100 (DX6 checks them), `rhw` and bucket conventions (same game code, so expected identical)

**C. Texture internals (rebuilt against DX6 through the adapter).**
- HD fonts: k× font slots 0x4E-0x51 in A8R8G8B8, GDI redraw into the locked surface, video-copy refresh
- The EAX message (own slot `0xF0`)
- HD textures: 4× slot descriptors, the file pool, compressed DXT1 slots (`tdx_write`, `th_skip`); DXT1 needs the DX6 device to list a DXT1 format
- Texture log and dump (hashing is renderer-independent; the record and limits are not)

**D. Not needed.** The DX7-only exports (lights, buffers, transforms); the game never calls them.

## 5. Phases

| # | Step | Exit check | Status |
|---|---|---|---|
| 0 | Groundwork: renderlog (both renderers, same log), DX6 vs DX7 compared | DX6 session without access violations | **done** (sessions 21880, 27124) |
| 1 | Two targets from one source: `D3d6Lib.dll` proxy forwarding to `D3d6Lib_orig.dll`, class A features on, class B/C off; install both | DX6 session: widescreen correct, enlarged text, HUD clicks right, no crash in 30+ minutes; replay ALL PASSED | |
| 2 | Class B on for DX6 | every HUD layout and the menus in game; conversation layouts; replay tests unchanged | |
| 3 | Map the DX6 texture manager (static + a renderlog-style probe): record layout, surfaces, cache and refresh, format list (A8R8G8B8? DXT1?), maximum texture size; RENDERER_API "DX6" section | the adapter's DX6 half written and tested offline where possible | |
| 4 | HD fonts on DX6 | every redrawn font in game, sharp at 4K | |
| 5 | EAX message, HD textures (and `Compress` if DXT1 is offered) | first areas with HD textures, memory flat | |
| 6 | Release: README (pick a DX6 device; DX7 not recommended), installer, `Stock` test, CHANGELOG, a long DX6 soak | 2-hour session without a crash | |

Rough size: phases 1-2 small (build plumbing, testing), phase 3 medium (reverse engineering, like the DX7 texture work), phases 4-5 medium (porting known code through the adapter), phase 6 small.

## 6. Risks and open questions

- **Text sharpness in DX6:** UCyborg's ReadMe reports blurry text in DX6 (texel alignment); the launcher's `TexelCenter` option does nothing (DEVLOG 2026-12-24: never read; captures identical at 0 and 1). Our HD fonts may hide it; to check in phase 1.
- **DX6 on the user's 4K monitor through DDrawCompat:** session 27124 ran at the same mode index as DX7 (`OpenMode` mode 39); to confirm 3840×2160 and v-sync in phase 1.
- **Texture formats and sizes under Direct3D 6:** A8R8G8B8 for the font pages, 1024² surfaces, DXT1: unknown until phase 3.
- **Crash-free is one 18-minute session so far.** Phase 1 and 6 are long sessions on purpose; renderlog can stay installed beside the proxy for its crash records.
- **The DX7 corruption stays unexplained.** If it is ever found (a hardware watchpoint on the node table, or the DX7 renderer's unchecked material index), DX7 could come back; nothing in this plan removes it.
- **Allis path:** separate (GOG's `SkipAiFix`), not part of this plan.

## 7. Decisions for the user

1. Keep building the DX7 proxy (for comparison, marked not recommended), or drop it from releases? Suggested: keep building, don't ship it as the default.
2. Install both proxies, or only DX6? Suggested: both, the player picks in the launcher.
3. Start with phase 1 on a new branch (`dx6`) after `texture-work` is merged into `main`.
