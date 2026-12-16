# Plan: memory savings

Written 2026-12-06 (user's request). Status: **plan only. Nothing built, nothing changed; build an item only when the user says so.** Every item lists what it saves, what it costs to build and what could go wrong. The order in section 4 is a proposal.

---

## 1. Why this matters

- The game is a **32-bit program that is not large-address-aware**: Windows gives it **2 GB** of address space, shared by the exe, every DLL (ours, the renderer, DXWrapper, DSOAL), the game's heaps and every texture copy the renderer and DXWrapper keep in system memory.
- What the logs show today (`memory:` lines, `[Debug] TextureLog=1`, test folder at 4K): about **927 MB committed** and about **968 MB free**, the largest free block **708 MB**. So there is room today, but HD texture packs, larger font pages and DXWrapper's copies all draw from the same 2 GB, and **fragmentation** (the largest free block) runs out before the total does.
- Two kinds of memory count here:
  - **Address space we reserve ourselves** (static buffers in our DLL, our own texture slots). We control all of it.
  - **Texture memory** (the renderer's surfaces, DXWrapper's `D3DPOOL_MANAGED` system-memory copy of each texture, video memory). Each texture we make costs **at least twice**: once in video memory, once as DXWrapper's managed copy in our 2 GB (TEXTURE_LOADER_PLAN 9.11).
- `[Textures] FullColor=1` (experimental, off by default, 2026-12-16) adds **32 MB** (measured: 1273 -> 1305 MB committed after 122 uploads; ~580 MB free in play, largest block 388 MB).

## 2. What we use today (measured from the build, 2026-12-06)

Our DLL's `.data` + `.bss` is **22.88 MB of address space**, reserved at load whether or not a feature is on. The largest pieces:

| Buffer | Size | Used by | Needed when |
|---|---|---|---|
| `g_fpgPage` | 4 MB | HD font pages (`font_hd.inc`) | a font is redrawn (default) |
| `g_fpgBuf` | 1 MB | HD font pages | same |
| `g_enPix` | 4 MB | EAX notice (`eax_notice.inc`, `EN_SIDE` 1024) | 10 seconds after start, only when EAX is missing |
| `g_enZero` | 1 MB | EAX notice | same |
| `g_whPix` | 4 MB | extended HUD (`wide_hud_dll.inc`) | `Hud=extended`, only until the texture is written |
| `g_whP74`, `g_whP77`, `g_whPB` | 384 KB | extended HUD page reads | same |
| `g_thUp0` | 2 MB | HD textures (`TH_BLOCK`) | `[Textures]` with a pack |
| `g_thDxtTmp0` | 512 KB | HD textures, compression | same |
| `g_tdBlocks` | 512 KB | `[Debug] TextureDxtTest` | developer test only |
| `g_cap` (6000 entries) | ~650 KB | frame captures | `[Debug] FrameCapture=1` |
| `g_tlPack` (16384), `g_thList` (8192), `g_tlSeen` (8192) | several hundred KB | texture log and HD index | `TextureLog` / a pack |
| text decode, hover log tables | smaller | debug log | `Log=1` |

Our texture slots:

| Slot | Size | Format | Memory (each copy) |
|---|---|---|---|
| Font pages `0x4E`–`0x51` | 1024 × 1024 (k = 4 at text sizes above 200 %) | A8R8G8B8 | 4 MB each, **16 MB**, plus DXWrapper's copies |
| Extended HUD `0xF3` | 1024 × 1024, **only 128 rows used** | A8R8G8B8 | 4 MB |
| EAX notice `0xF0` | 1024 × 1024 | A8R8G8B8 | 4 MB (for a 10-second message) |
| HD texture slots | 1024² per enlarged slot | DXT1 (`Compress=1`) | 512 KB each |

---

## 3. The items

### M1. Extended HUD texture: 1024 × 128 and free the buffers after upload (the first suggestion)

> **Built and taken out again on 2026-12-16 (user: back to the 4 MB version); not in the mod. What was tried:** the renderer makes every surface square (`0x1000F800`), so 1024 × 128 would have become 1024 × 1024 again. Now **512 × 512 A1R5G5B5** (the art's own 16 bits), the bar in two halves (rows 0-79 and 96-175), fills at 192-223: **0.5 MB per copy instead of 4**. The pages and the picture are one heap block (0.9 MB) freed after the upload and built again after a texture reset: our DLL is 19.28 MB in memory instead of 23.66. In game it looked the same (DEVLOG 2026-12-16).

- **Today:** slot `0xF3` is 1024 × 1024 A8R8G8B8 (4 MB per copy), of which the bar uses rows 0–79 and the fills rows 96–127. The finished picture `g_whPix` (4 MB) and the page buffers (384 KB) stay in our DLL for the whole session.
- **Change:**
  1. Make the slot **1024 × 128** (512 KB per copy). If the renderer or a graphics card refuses non-square textures (D3D7 caps: `D3DPTEXTURECAPS_SQUAREONLY`, already logged by `GetCaps` in texture_log.inc), fall back to a **256 × 256 layout**: the bar cut into four 256-wide strips stacked, fills likewise, with the UVs in `wh_emit` mapped per strip.
  2. Build the picture into a **heap buffer** (`VirtualAlloc`) that is freed after the texture is written; keep only the page checksums. On a texture reset (alt-tab, device lost, the game re-creating its textures) read the pages again and rebuild (a few ms, the same code as at start).
- **Saves:** about **3.5 MB per texture copy** (×2 with DXWrapper's managed copy = ~7 MB) plus **~4.4 MB** of our static buffers: **roughly 10 MB** in all; what stays is about 1.5 MB.
- **Effort:** small. The atlas row numbers move (V coordinates divided by 128 instead of 1024); the harness tests the UVs and the build already.
- **Risks:** some old cards want square textures (the 256² fallback); the rebuild path after a reset must be play-tested (alt-tab in each `[Display] Mode`).

### M2. EAX notice: smaller texture, buffers only while shown

- **Today:** a 1024² A8R8G8B8 slot and **5 MB** of static buffers (`g_enPix`, `g_enZero`), for a message shown **10 seconds**, and only when EAX is missing.
- **Change:** size the slot to the message (e.g. 1024 × 256 or 512 × 128 at its scale), build in a heap buffer freed after upload, and after the 10 seconds release the slot's surface (or leave it to the next texture reset). When EAX works, allocate nothing.
- **Saves:** **5 MB** of address space always; up to ~7 MB of texture copies while shown.
- **Effort:** small to medium (releasing a slot inside the renderer's texture manager needs checking; keeping the slot but shrinking it is the simple half).
- **Risks:** low. The message is a debug-style notice already tested by `tests/eax/`.

### M3. Font pages: pick the size from the text sizes actually used, and free the build buffers

- **Today:** four font slots at k = 4 (1024², A8R8G8B8): **16 MB per copy**, ~32 MB with DXWrapper's copies; `g_fpgPage` (4 MB) and `g_fpgBuf` (1 MB) static.
- **Change:**
  1. Choose k **per font page** from the largest `[Text]` size that uses that font (k = 2 for a font only shown at 100–200 %), rather than one k for all four.
  2. Heap-allocate `g_fpgPage`/`g_fpgBuf` for the redraw and free them after (they are needed again only on a reload or texture reset, which already redraws).
  3. Look at a smaller format: the pages are coverage plus a few font colours. **A4R4G4B4** (half the size) may be enough for the outlined fonts; **A8** (alpha only, a quarter) needs the colour from the vertex, which the game does not supply for all fonts. Needs a quality comparison in game first.
- **Saves:** 1 and 2: **5 MB** static + 12 MB per page dropped to k = 2 (×2 copies). 3: half of what remains.
- **Effort:** 1 and 2 medium (the k is used by metrics, cells and UV scaling: `g_fpgK` is global today); 3 medium plus a look test.
- **Risks:** text at the edge of a k step looking softer; the per-place font copies sharing a page must agree on k.

### M4. Static buffers only when their feature is on

- **Today:** every debug and feature buffer is in `.bss`, so **all 22.88 MB** are reserved even with logging and HD textures off.
- **Change:** turn the large ones into heap allocations made when their setting is read: `g_tdBlocks` (DXT test), `g_cap` and the capture tables (`FrameCapture`), `g_tlPack`/`g_tlSeen` (`TextureLog`), `g_thUp0`/`g_thDxtTmp0`/`g_thList` (only with a pack), hover and text-decode tables (`Log=1`). M1–M3 move theirs too.
- **Saves:** for a player with the shipped defaults (logs off, no pack), **most of the 22.88 MB**; with everything on, nothing (the same memory, just allocated later).
- **Effort:** medium, mechanical: no C runtime, so `VirtualAlloc` with a null check; each user of a buffer must handle "not allocated" (the feature is then off).
- **Risks:** an allocation failing late; a missed null check. The replay harness can test each feature with its buffer absent.

### M5. HD textures: do not enlarge textures that have no pack file

- **Today:** with a pack and `Compress=1`, **every** ordinary slot is created at 4× and the originals without a pack file are uploaded enlarged as solid DXT1 blocks: **512 KB** each instead of their **64–128 KB** original size, with no gain in quality.
- **Change:** create a slot at 4× only when the pack has a file for its hash (the index is read at `BeginTextureCreation`, before the slots are made); otherwise leave the slot at the game's size and format.
- **Saves:** depends on the pack's coverage: for each texture the pack lacks, ~400–450 KB per copy (×2). With a partial pack, tens of MB.
- **Effort:** medium. A hash is known only at upload, not at creation; it needs the slot-to-hash mapping from the previous session (or the game's file name -> hash list in `textures_interface.txt`-style form) or a re-create on first upload.
- **Risks:** slots the game re-uses for another texture later; the mapping going stale.
- **Also look at:** `CacheMB` (64, the file pool) and `[Textures] ReserveMB` (384, the budget): both could follow the measured free memory at start instead of fixed numbers.

### M6. DXWrapper's managed copies

- **Today:** DXWrapper (`Dd7to9`) creates textures in `D3DPOOL_MANAGED`, which keeps a **system-memory copy of every texture** in our 2 GB (TEXTURE_LOADER_PLAN 9.11). That doubles everything above, the game's own textures included.
- **Change:** test DXWrapper's options that change this (TEXTURE_LOADER_PLAN 9.11, test G0a: `D3d9to9Ex`, which uses `D3DPOOL_DEFAULT` with no system copy), measure with the `memory:` lines, and check alt-tab and device loss in each `[Display] Mode`.
- **Saves:** potentially **the largest item**: up to the whole texture total once over.
- **Effort:** a test first (settings only, no code); our own textures may then need rewriting after a device reset.
- **Risks:** `D3d9to9Ex` changes device-loss behaviour, which already ends exclusive mode on a second alt-tab (KNOWN_CRASHES #3).

### M7. Large-address-aware (the headroom option)

- One bit in the exe raises the limit from 2 GB to **4 GB** on 64-bit Windows. Written up in [`LARGE_ADDRESS_AWARE.md`](LARGE_ADDRESS_AWARE.md): **not planned** (it changes the exe, and old code may assume low addresses). Listed here as the alternative if M1–M6 are not enough.

### M8. Measuring (do this first)

- Before and after every item, the same check: a **per-feature breakdown** in the log at start and at each area change (our static reservation, each of our slots by size and format, the HD pool, committed and free memory and the largest free block), using the existing `memory:` lines (`VirtualQuery` walk, texture_log.inc).
- A baseline session with the shipped defaults, one with `Hud=extended`, one with an HD pack, at 4K.
- **Effort:** small. It makes every saving above a measured number instead of an estimate.

---

## 4. Proposed order

| # | Item | Saves (estimate) | Effort | Status |
|---|---|---|---|---|
| 1 | M8 measuring | — | small | not built |
| 2 | M1 extended HUD texture | ~8-11 MB | small | built and reverted 2026-12-16 (user) |
| 3 | M2 EAX notice | ~5–12 MB | small | not built |
| 4 | M4 buffers only when on | most of 22.88 MB (defaults) | medium | not built |
| 5 | M3 font pages | 5 MB + up to ~24 MB | medium | not built |
| 6 | M5 HD textures without a pack file | tens of MB (partial packs) | medium | not built |
| 7 | M6 DXWrapper managed copies | up to the texture total | test first | not built |
| — | M7 large-address-aware | +2 GB | — | not planned |

## 5. Decisions (the user's)

- 2026-12-06: write this plan, starting with the extended HUD texture (M1). Nothing built yet.
