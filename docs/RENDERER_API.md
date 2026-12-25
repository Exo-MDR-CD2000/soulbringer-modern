# Stealth renderer plug-in interface

Soulbringer uses the "Stealth" engine. Its renderer is a plug-in DLL (`D3d7Lib.dll`, `D3d6Lib.dll`, `sft8lib.dll`) exporting 76 `cdecl` functions. The loader at `0x694D50` stores the function pointers in the renderer object at `[0x35767D4]`. Calls look like:

```
mov  eax, [0x35767D4]
call [eax + offset]
```

## Drawing model

- The game transforms and projects everything on the CPU. The `Set*Transform` functions exist, but the game never calls them.
- `AddTri(bucket, material, nTris, ptr)` returns a pointer to `3*nTris` vertices. The game fills them in, then calls `CommitTri(bucket, material, nTris)`.
- `AddTriStrip` returns `nTris+2` vertices, `AddLine` returns `2*n`.
- Vertex format, 32 bytes: `float x, y, z, rhw; DWORD diffuse, specular; float u, v` (`D3DFVF_XYZRHW|DIFFUSE|SPECULAR|TEX1`). 2D elements use `rhw=1` and a tiny, but not exactly zero, `z`.
- Frame: `StartScene`, `StartFrame` … `RenderAllBuffers` (several times) … `EndFrame`, `EndScene`.
- **Deferred drawing:** `CommitTri` only adds to the vertex count of the bucket (`[slot+0xE8]+0x48`). Vertices stay in the renderer's buffer and are read at `RenderAllBuffers` / `EndFrame`. Until then, a proxy can adjust them in place.
- First argument = bucket: in practice 0 = full-screen art, 2 = sprites, 3 = text. Second = material (texture handle; handles are reused between screens).
- **Filtering by bucket (seen, 2026-12-06/07):** bucket 0 (tiles, caller `4B686A`) is drawn point-sampled, bucket 2 (sprites, caller `4A9195`) smoothed (bilinear); measured in 4K screenshots as the share of 1-2 px colour runs (about 0 vs about 0.9). Bucket 0 is drawn before bucket 2 in each `RenderAllBuffers` pass, so a sprite moved into bucket 0 goes under every sprite of the same pass. Where the filter state is set (per bucket or per material) is not yet logged (docs/OPTIONS_SCREEN_SHARPNESS.md section 6, phase 0).
- **Passes seen (2026-12-07):** in gameplay the compass sprite (slot 59) is drawn in a pass of its own after the HUD's, together with the world (session 6180 capture 11); the yes/no box (slots B/C) is drawn in its own pass on the main menu and the save list, but in the same pass as the options screen's sprites (before it) when opened from the in-game options (capture 14).
- Depth conventions seen in the game: flat 2D UI `rhw≈1`; **UI 3D models** (inventory items, right-column icons) `rhw≈0.333`; the world `rhw < 0.002`. **Depth of 2D UI (2026-12-16):** `z = 1.526e-5 * d`; `d` is the game's counter `0x6B8144`, from 9.9 down by a step per layer (background, texts), set to 2.0 for tooltips; UI 3D models are at `d` = 1/rhw, about 3, so they hide texts they overlap but no tooltip (`[Fixes] ItemNumbers`). Classify by `rhw` (the proxy uses `rhw < 0.1` = world); never test `z == 0`.
- **Buffer size and early draws (2026-12-07, docs/TEXT_BUFFER_OVERFLOW_PLAN.md):** `Initialise`'s struct `+0x28` is the vertex buffer size per (bucket, material) per pass; the renderer's default is 1500, the game passes 2000 (exe `0x5975D8`, the struct at `ebp-0x9C`, call `0x597602`). `AddTri` (D3d7Lib_orig `0x10004A50`) gets its vertices from `0x1000B6D0`: when the current buffer has no room it is drawn at once (`0x1000A5A0`) and started again at index 0, so earlier vertices of that material are drawn before `RenderAllBuffers` (a proxy that edits vertices in place must do so first); a new buffer is made by `0x100078B0`. The buffer manager is at load base `+0x786A4` (`[0]` the size, `+0x408 + 4*kind` buffers made, `+0x608`/`+0x60C` handles / in use); the renderer is often relocated (seen at `0C950000`, `0C8D0000`), so addresses are taken from its load base. Measured: the Andrus letter needs 2124 text vertices in one pass at 4K, 1506 at 1080p; the game makes about 18 vertex buffers (64 KB each at 2000).

## Who draws what (return addresses in SoulbringeVCnoeax.exe)

| Caller | Content |
|---|---|
| `0x004B686A` | Full-screen art and large HUD tiles (menu backgrounds in 6 tiles of 213.33×240 canvas units; HUD column and bottom bar tiles) |
| `0x004A9195` | Sprites: HUD ornaments, sliders, bulbs, portraits, **mouse cursor** (material `0x52`, 32×32 px) |
| `0x0042B0BC` | Text, in batches of ≤10 glyphs per font material (`0x4E`–`0x51`), inside `0x42B020` |
| `0x00456ABD` | Hover highlights and small helper quads |
| `0x0048EA4B` | 3D meshes: world objects **and** UI item models (z=0) |
| `0x0050E8F1`, `0x0050ED97`, `0x0050EFE6`, `0x0042C76B`, `0x0043B4F1`, `0x00506CBE` | World geometry (terrain, buildings, characters) |
| `0x0048ECAB`, `0x0048EEEB`, `0x0041E4F5`, `0x0055950E`, `0x0053E5BB` | Effects, particles, sky, small 3D UI |

## Function table

"Used" means the exe calls it during normal play. Offsets are into the renderer object.

| Offset | Function | Used |
|---|---|---|
| `0x14` | `Detect` | yes |
| `0x18` | `Initialise` | yes |
| `0x1c` | `SelectDevice` | yes |
| `0x20` | `OpenMode` | yes |
| `0x24` | `CloseMode` | yes |
| `0x28` | `SetBufferClear` |  |
| `0x2c` | `StartScene` | yes |
| `0x30` | `StartFrame` | yes |
| `0x34` | `EndFrame` | yes |
| `0x38` | `EndScene` | yes |
| `0x3c` | `FlipScene` | yes |
| `0x40` | `BufferLock` |  |
| `0x44` | `BufferUnLock` |  |
| `0x48` | `RenderAllBuffers` | yes |
| `0x4c` | `GetStatusData` |  |
| `0x50` | `SetRenderTarget` |  |
| `0x54` | `BeginTextureCreation` | yes |
| `0x58` | `CreateTexture` | yes |
| `0x5c` | `EndTextureCreation` | yes |
| `0x60` | `OverWriteTexture` | yes |
| `0x64` | `DestroyAllTextures` | yes |
| `0x68` | `SetGlobalPalette` | yes |
| `0x6c` | `SetUpFog` |  |
| `0x70` | `SetFog` |  |
| `0x74` | `RenderStateSetStage` |  |
| `0x78` | `RenderStateSet` | yes |
| `0x7c` | `RenderStateValidate` | yes |
| `0x80` | `SetLocalToWorldTransform` |  |
| `0x84` | `SetWorldToViewTransform` |  |
| `0x88` | `SetViewToScreenTransform` |  |
| `0x8c` | `CreateLightSlot` |  |
| `0x90` | `AddLight` |  |
| `0x94` | `SetLightState` |  |
| `0x98` | `SetLightPosition` |  |
| `0x9c` | `SetLightDirection` |  |
| `0xa0` | `SetLightColour` |  |
| `0xa4` | `DestroyLight` |  |
| `0xa8` | `DestroyLightSlot` |  |
| `0xac` | `SetCurrentLights` |  |
| `0xb0` | `SetMaterial` |  |
| `0xb4` | `AddDot` |  |
| `0xb8` | `AddLine` | yes |
| `0xbc` | `AddTri` | yes |
| `0xc0` | `AddTriStrip` | yes |
| `0xc4` | `AddDotToOrderTable` |  |
| `0xc8` | `AddLineToOrderTable` |  |
| `0xcc` | `AddTriToOrderTable` | yes |
| `0xd0` | `AddTriStripToOrderTable` |  |
| `0xd4` | `CommitDot` |  |
| `0xd8` | `CommitLine` | yes |
| `0xdc` | `CommitTri` | yes |
| `0xe0` | `CommitTriStrip` | yes |
| `0xe4` | `CommitDotToOrderTable` |  |
| `0xe8` | `CommitLineToOrderTable` |  |
| `0xec` | `CommitTriToOrderTable` | yes |
| `0xf0` | `CommitTriStripToOrderTable` |  |
| `0xf4` | `AddPrim` |  |
| `0xf8` | `CommitPrim` |  |
| `0xfc` | `AddIndexedPrim` |  |
| `0x100` | `CommitIndexedPrim` |  |
| `0x104` | `GetVertexBuffer` |  |
| `0x108` | `ReturnVertexBuffer` |  |
| `0x10c` | `LockVertexBuffer` |  |
| `0x110` | `UnLockVertexBuffer` |  |
| `0x114` | `GetIndexBuffer` |  |
| `0x118` | `ReturnIndexBuffer` |  |
| `0x11c` | `DirectCommitPrim` |  |

Offsets above `0x11c` (`DumpScene`, `SetLightingModel`, `StealthExtension`, …) follow in export order. The exe calls `StealthExtension` (`0x140`) with arguments 1 and 4 after `OpenMode`.

## Exports of D3d7Lib.dll (ordinal order)

`AddDot`, `AddDotToOrderTable`, `AddIndexedPrim`, `AddLight`, `AddLine`, `AddLineToOrderTable`, `AddPrim`, `AddTri`, `AddTriStrip`, `AddTriStripToOrderTable`, `AddTriToOrderTable`, `BeginTextureCreation`, `BufferLock`, `BufferUnLock`, `CloseMode`, `CommitDot`, `CommitDotToOrderTable`, `CommitIndexedPrim`, `CommitLine`, `CommitLineToOrderTable`, `CommitPrim`, `CommitTri`, `CommitTriStrip`, `CommitTriStripToOrderTable`, `CommitTriToOrderTable`, `CreateLightSlot`, `CreateTexture`, `DestroyAllTextures`, `DestroyLight`, `DestroyLightSlot`, `Detect`, `DirectCommitPrim`, `DirectIndexedCommitPrim`, `DumpScene`, `EndFrame`, `EndScene`, `EndTextureCreation`, `FlipScene`, `GetDllDescription`, `GetIndexBuffer`, `GetStatusData`, `GetVertexBuffer`, `Initialise`, `LockVertexBuffer`, `OpenMode`, `OsSetWindowHandle`, `OsTaskSwitch`, `OverWriteTexture`, `RenderAllBuffers`, `RenderLogo`, `RenderStateSet`, `RenderStateSetStage`, `RenderStateValidate`, `RenderTest`, `ReturnIndexBuffer`, `ReturnVertexBuffer`, `SelectDevice`, `SetBufferClear`, `SetCurrentLights`, `SetFog`, `SetGlobalPalette`, `SetLightColour`, `SetLightDirection`, `SetLightPosition`, `SetLightState`, `SetLocalToWorldTransform`, `SetMaterial`, `SetRenderTarget`, `SetUpFog`, `SetViewToScreenTransform`, `SetWorldToViewTransform`, `StartFrame`, `StartScene`, `StealthExtension`, `UnLockVertexBuffer`, `ViewTexture`

## Textures (from the font page research, 2026-11-22)

| Call | Arguments | Notes |
|---|---|---|
| `CreateTexture(slot, desc)` | `desc+4` width, `+8` height, `+0xC` 1, `+0x10` format 4, `+0x14` flags (0x40 for the font pages), `+0x2C` 2, `+0x30` 0x10, `+0x34` palette pointer | ~113 slots at startup (`0x678A5C`, `0x678ACC`), all 256×256 |
| `OverWriteTexture(slot, 0, pixels)` | source pixels, 8-bit palette indices for the font pages (index 0 = empty) | cdecl, 3 args; game callers `0x492906`, `0x4929A2`, `0x492A26`, `0x4C426D`… |
| `SetGlobalPalette(0, 256, rgb)` | 256 × RGB at `0x1FFDBCC` | from `0x5C3D70` and `0x597444` |

Font pages: slots **0x4E–0x51** = the font materials of the `.fnt` records. Texture coordinates reach the renderer as fractions (texel × 1/256 in the glyph flush `0x42B024`), so a page created larger at the same layout needs no change in the game.

Inside `D3d7Lib_orig.dll` (base 0x10000000): renderer object `[0x100786CC]`; slot record `[obj + 0x1B54 + 4*slot]`: `+0` source width, `+4` source height, `+8` surface size, `+0xC` bytes per source pixel, `+0x20`/`+0x24` source/surface format codes (1 / 4 for the font pages), `+0x34` mip levels, `+0x54` the `IDirectDrawSurface7`. `OverWriteTexture` = `0x1000F380`: lock (`+0x64`), expand the source to the surface size with nearest sampling if they differ (`0x1000F880`), convert the format (`0x1000F9D0`), unlock (`+0x80`).

Texture cache (step 4 finding, 2026-11-22): slot surfaces live in system memory; drawing uses a video-memory cache entry `[obj + 0x1F54 + 4*i]` (device texture at entry `+0x3C`, bound with `SetTexture`, device vtable `+0x8C`). The slot record `+0x60` holds the cache index (-1 after `CreateTexture`, assigned at `EndTextureCreation`); `OverWriteTexture` refreshes the cache from the surface after unlocking (`0x1000E7F0(slot, index)`). The refresh is `IDirect3DDevice7::Load(cache texture, NULL, surface, NULL, 0)` (device `[0x10021FC8]`, vtable `+0xAC`, at `0x1000E8B5`). So writing to the surface after an upload reaches the screen only after the same `Load`. An A8R8G8B8 *source* (code 0x80) is not a way around it: the renderer reads its bytes as A,R,G,B and keeps 1-bit alpha.

Format codes and surfaces (surface probe, session pid 16880, and static, 2026-11-22):
- **Format codes are bit flags**: `0x1000F7D0` returns the bit index; the conversion `0x1000F9D0` decodes the source with converter `[obj + 0x102C + 4*bit(src code)]` into an intermediate buffer and encodes with `[obj + 0x10AC + 4*bit(surface code)]`.
- `CreateTexture` (`0x1000E930`) copies `desc+0..+0x38` into the record at `+0x14` (so record `+0x24` = `desc+0x10`, the **requested surface format code**) and picks the DirectDraw pixel format by looking that code up in the device's texture-format list (`0x100026B0`: device `[0x100785E4]`, entries of 0x28 bytes from `+0x3D0C`, count `+0x44DC`, code at entry `+0x24`; result in record `+0x50`). A second list of the same shape is at `+0x3538` (count `+0x3D08`).
- Surface size: `0x1000F800(w, h, flags)`, next power of two; flags from `desc+0x30` (`0x20` → doubles, `0x80` → clamps sizes ≥ 512 to 256). The font pages have `desc+0x30` = 0x10, so a larger page should not be clamped (to confirm in step 3).
  Read in full 2026-12-01 (called from `CreateTexture` at `0x1000EAD5`; argument bit 0 = desc `0x20`, bit 1 = desc `0x80`): size = the highest power of two of max(w, h); if that is ≥ 512 and bit 1 is set, 256; **if it equals both w and h (a square power-of-two texture), w is returned unchanged**; otherwise size << bit 0. So `0x20` never enlarges a square power-of-two texture: every game slot (256²) keeps a 256 surface whatever its flags (confirmed in game, session 2280). Its 0x10 bit sets the record's mip count to 1 when the source code (`+0x20`) matches (`0x1000EA9A`).
- **Measured on the user's PC (DDrawCompat):** all 113 slots, code 1 (8-bit indices) and code 4 (16-bit) sources alike, get **A1R5G5B5** surfaces (R `7C00`, G `03E0`, B `001F`, **A `8000`: 1-bit alpha**), 256×256, pitch 512, one level, caps `00401808` (texture, **system memory**, mipmap, complex), no colour key. Font pages: index 0 → `0x0000` (transparent), any other index → `0x8000 | (r>>3)<<10 | (g>>3)<<5 | b>>3` (truncation): matches every texel of all four pages.

Texture formats the renderer offers (device list, user's PC with DDrawCompat, session pid 12556). The code is what `desc+0x10` asks for; "bit" is what `0x1000F7D0` returns (highest set bit + 1), the index into the converter tables:

| Code | Bit | Format | Converter |
|---|---|---|---|
| 0x1 | 1 | 8-bit palette indices (source only, not in the list) | decoder only |
| 0x2 | 2 | **A4R4G4B4** | both |
| 0x4 | 3 | A1R5G5B5 (all game textures today) | both |
| 0x8 | 4 | X1R5G5B5 | both |
| 0x10 | 5 | R5G6B5 | both |
| 0x40 | 7 | X8R8G8B8 | both |
| 0x80 | 8 | **A8R8G8B8** | both |
| 0x200 / 0x400 | 10 / 11 | L8 / A8L8 | both |
| 0x2000 / 0x4000 | 14 / 15 | bump-map formats (V8U8 / X8L8V8U8-style) | both |
| 0x10000–0x100000 | 17–21 | DXT1–DXT5 | — |

The font slot's record `+0x50` points at list entry 3 (code 4), which confirms the entry layout (DDPIXELFORMAT at `+0`, bits per pixel at `+0x20`, code at `+0x24`). Bytes per source pixel by bit (`orig+0x2060C`): 0 1 2 2 2 2 3 4 4 1 1 2 1 2 2 3 2.


## Other engine facts used by the proxy

| What | Where |
|---|---|
| Screen width / height (pixels) | `[0x367370C]` / `[0x3673708]` |
| Projection scales (computed at `0x4DC540`) | x `0x2A98708`, y `0x2A98710`; zoom `[0x6B83FC]`; widescreen patch at `0x4DC5CD` |
| Text: string layout (UTF-16, `[[ecx]+i*2]`) | `0x4345A4`, called from `0x432300` |
| Text: glyph flush per text object | `0x42B024`, called from `0x635462`; list at `[[0x1E4CFBC]+4]+8`, next at `+0x510` |
| Game text files | `lang\english\*.uni` (UTF-16) |
| DirectInput (`DirectInputCreateA`, version 0x700) | object `[0x3673628]`; device wrappers `[0x367361C]`, `[0x3673620]`, device at wrapper+8 |

## Texture creation and the proxy's own texture (2026-11-28)

- **The game creates its textures once, at start-up, before the first frame:** `BeginTextureCreation` (from `0x6788C1`), ~113 `CreateTexture` calls (`0x678A5C`, `0x678ACC`), `EndTextureCreation` (from `0x678BB4`); `DestroyAllTextures` at shutdown. A slot gets its cached video-memory copy (record `+0x60`) only at `EndTextureCreation`, so a texture of the proxy's own must be created **inside** the game's creation (the proxy calls `CreateTexture` itself just before forwarding the game's `EndTextureCreation`). Waiting until the first frame is too late: the first EAX-message build did that and never got its texture.
- **Slot `0xF0`** is used by Soulbringer Modern for the EAX message (`src/eax_notice.inc`): 1024 x 1024 A8R8G8B8 from a copy of the font-page descriptor; the game never uses it (the proxy checks and gives up if the game ever creates `0xF0`). Filled through the font redraw's path: the renderer's own upload of a transparent page, then the surface written directly and `IDirect3DDevice7::Load` (`fpg_write_pixels`, font_hd.inc).

## DXT1 slots and skipping the renderer's upload (2026-12-01)

- **The renderer creates a DXT1 slot** when `CreateTexture`'s descriptor asks for surface code `0x10000` (`desc+0x10`; the source code `desc+0xC` still sets the record's bytes per source pixel): record codes `4 -> 10000`, a `1024x1024` surface with pixel format flags `DDPF_FOURCC` (`4`) and FourCC `DXT1` (`0x31545844`), linear size 524,288 bytes (the `lPitch` field of the locked `DDSURFACEDESC2`), caps `00401808`; it gets a video copy at `EndTextureCreation` like any slot, and `IDirect3DDevice7::Load` from the surface works (DXT test, pid 18888).
- **It cannot upload into one:** there is no converter for codes `0x10000`-`0x100000` (section above), so `OverWriteTexture` must never be forwarded for a DXT1 slot. Soulbringer Modern writes the blocks itself (lock, copy rows of blocks, unlock, `Load`) and points the call at an empty cdecl function instead; **the game ignores `OverWriteTexture`'s result** at all five call sites (`0x492906`, `0x4929A2`, `0x4C426D`, `0x4C42DE`, `0x4C452E`: `add esp` and go on).
- **Memory** (committed, in the game's process): a DXT1 slot at 1024² +516 KB at creation and nothing at its first upload; an A1R5G5B5 slot of the same size +2,052 KB at creation and +2,048 KB at its first upload (its video copy is made in the process then). The renderer's own conversion costs ~4.7 ms per 256² upload (session 21892).
- **Flag `0x40` in the description (`desc[5]`, record `+0x28`) = compress the video copy:** if the device lists DXT1 (`0x100026B0`), the copy is made in DXT1 whatever the surface format (`0x1000E664`), and `Load` compresses into it. The game sets it on every slot unless `[0x35767DC]` is non-zero (2026-12-16; read in the code, matches the screenshots).

## Text quads with material 0 (2026-11-30)

- In wrapped text (`0x432094` draw paragraph) the game adds a glyph for every **space**. A space's font record has **material 0** (no texture) and zero height, but the glyph flush (`0x42B024`) adds −1/32 and +1/32 to the corners (global offsets `0x3678450`…), so it reaches the renderer as a quad 1/16 px tall in its own text batch with material 0. Direct3D 7 samples pixel centres at integer coordinates, so the quad straddling a pixel row is drawn as a **1 px line** (as wide as the space: 4 px at the original size, 8 px at 200 %). Soulbringer Modern collapses such quads to zero area (`[Debug] HideSpaceQuads`, docs/TEXT_SPACE_LINES.md).

## Sharp UI passes and world draws (2026-12-21)

- `HudCompass` keeps the tile bucket across gameplay passes and submits the rotated compass after the bar and orbs. `OptionsScreen` submits the controls before `DialogBoxes`. Their atlas endpoints are exclusive after correction.
- `SharpCursor` captures the placed `004A9195` quad before collapsing the original. At a real draw boundary, `RenderAllBuffers` finishes previous buckets and `tbf_pass_end` resets the counts. `sc_emit` submits the full frame in bucket 0 for the pending game draw. An early layout flush alone never triggers that extra pass. F10 gets the same corrected vertices and bucket for its panel redraw. The capture logs the original UVs and placed coordinates before collapse. Check the separate sharp cursor log and screenshot for output.
- In 39 gameplay captures, `00552D40` submitted 1,452 `AddTriToOrderTable` calls with first argument 2, using pages that include character parts. Their exact actor mapping and filtering are unverified. `0042C76B` also draws page 89 effects in bucket 1. Neither is sufficient evidence to change an entire rendering bucket.

## World frame diagnostics (2026-12-21)

The AddTri caller 0042C76B is shared. Validate the parent E8 target 0042C730 before reporting its return address. The sorted path at 00552D40 allocates by material and commits in reverse at 00553283. Pair each returned buffer with its commit and read six 32-byte vertices per quad before forwarding. The parent calls 00552C50. A batch is one submission group, not a verified actor ID.

During capture the proxy temporarily redirects verified calls at original DLL RVAs 3C8F, 3FB7, 9616, A69A and B1EA. It calls C5A0 first, then reads stage zero with IDirect3DDevice7::GetTextureStageState (slot 36, states 17/16/18 for min/mag/mip). Bucket comes from the state table at RVA 786C0 with stride 950 hex. Only 9616 supplies sortedMat from ESI+8. Elsewhere zero means unavailable. HRESULTs follow the same order, FFFFFFFF if no getter. Capture limits are 512 filter samples and 1024 sorted quads. Check skipped and droppedQuads. EndScene restores the calls and explicit unload retries restoration.

## Experimental character magnification (2026-12-21)

Session 4168 at 15:45 recorded 59 frames. Parent 004F98FF submitted the character batches. Slot m is stored as m+1 in the sorted entry (+8), whose vertex pointer (+18 hex) advances by 96 bytes per triangle. Matching by frame and material accounted for 6216 character triangles. Another 1216 sorted entries used unrelated materials.

With either character switch on, the proxy retains the 9616 call hook between captures and redirects the common sorted completion call at 9BC3. It verifies the game buffer store at 00552D45 and reads the buffer for each recognized commit at 00553283. Only bucket 2 entries matching a committed material and triangle address are eligible, once per triangle. Slots 37-3B hex are player candidates and 22-35 hex NPC candidates. Unknowns keep the game state. Stage-zero MAGFILTER is changed from linear to point and restored at completion. Filter captures sample after the override. The original MINFILTER, mip, depth and blend states remain in place. Switching both off removes the character hooks at the next scene. Explicit unload restores them too.

## Movement trail (experimental, confirmed in play 2026-12-24)

Session 32624 showed that the callback at 005B5195 did not identify the visible path. No game callback is patched now. At CommitTri 0042CB02, require bucket 1, material 59 hex, two triangles and parent 005D8619. The finished quad ends at the pointer in 034FA314. Check the 15-texel sparkle cells and world rhw. Match a directional progression of at least four consecutive animation columns with compact groups of six to ten particles. Reject rings, isolated particles and outliers. Very short, crowded or sharply curved paths may remain smooth.

Split only matched vertex ranges in their original batch. Save and restore stage-zero magnification per run. Capture counters distinguish eligible candidates from matches and successful draws. No overlay or changes to particle storage.

## Texture address modes (2026-12-24)

The game asks per material whether a texture repeats. `D3d7Lib_orig` turns material bits 2 (U) and 1 (V) into `D3DTSS_ADDRESSU`/`ADDRESSV` (stage states 13/14) through a two-entry table at RVA `204A0` = { 3 CLAMP, 1 WRAP }, read at RVA `CB18` and `CB3D` (`mov ecx, [ecx*4 + table]`, bytes `8B 0C 8D`). It calls `SetTextureStageState` only for bits that changed. 450 captures (354,674 draws) have no textured draw with coordinates outside 0..1. `[Fixes] TextureEdges` writes 3 into the WRAP entry and puts 1 back when off and at unload (`src/texture_edges.inc`).

## Depth and blend state (2026-12-24, HUD fade)

- **Depth buffer:** DXWrapper (`Dd7to9`) reports `Found depth stencil surface: D3DFMT_D24S8` (its log in the game folder): 24-bit depth (one step about 6e-8 of the 0..1 range) and an 8-bit stencil, unused by the game.
- **Device state read in gameplay** (`IDirect3DDevice7::GetRenderState`, vtable 21, device at `D3d7Lib_orig` + `0x21FC8`; read after the last world pass, session 9020): `ZENABLE=1`, `ZWRITEENABLE=1`, `ZFUNC=4` (LESSEQUAL), `ALPHATESTENABLE=1`, `ALPHAFUNC=5` (GREATER), `ALPHAREF=0`, `ALPHABLENDENABLE=1`, `SRCBLEND=5` / `DESTBLEND=6` (SRCALPHA / INVSRCALPHA), `STENCILENABLE=0`. So fully transparent texels draw nothing and write no depth, and 2D quads (z = 1.526e-5 * d) hold back the world drawn later by depth alone.
- **Pre-transformed vertices:** z is the depth written (0..1, no W-buffer); a proxy can put its own quads at any depth between the 2D UI (at most 1.51e-4) and the world (0.02 and more).
- **Gameplay passes after the world** (session 22212 capture 1): `RenderAllBuffers` from `005EF21A` (last world), `005EF44C` (empty), `005EFB36` (tooltip box bucket 4, the column's text bucket 3), `005EFC6A`, then the cursor alone before `EndFrame`. The proxy may call `RenderAllBuffers` itself to end a pass (`SharpCursor`, the HUD fade's pre-pass).
