# Texture loader plan: HD textures in the game (ROADMAP 0.4)

Written 2026-12-01. Status (updated 2026-12-03, on `main`): **phases 0 and 1 done and play-tested; most of phase 2 built; compressed HD textures (DXT1) on by default (`[Textures] Compress=1`, 9.12 #8), cached on disk (`DiskCache`, 9.13), packs up to 4096² with a `MaxSize` ceiling (default 2048, built and tested with a test pack, 9.14; the user considers it working); phases 3-5 open.** Results: sections 6a and 6b. **2026-12-02: section 9 reviews larger packs (the Nexus pack's planned 4096² update: does not load today, does not fit at full size; 2048² compressed is the plan) and compression quality (no near-lossless format open to Direct3D 7/9; better encoder, offline conversion, menus/HUD uncompressed).** Original status: plan only. Goal: load replacement textures larger than the game's own, starting with what is already proven to work by an existing mod on Nexus Mods, and fixing that mod's shortcomings. The 4 GB address-space idea that came up along the way is written up separately and is **not** part of this plan: [`LARGE_ADDRESS_AWARE.md`](LARGE_ADDRESS_AWARE.md).

---

## 1. Summary

- An existing Soulbringer texture mod on Nexus Mods (called "the Nexus mod" below) shows that **the original renderer accepts textures 4× larger than the game's own** (1024 × 1024 instead of 256 × 256). It does this with a proxy `D3d7Lib.dll`, the same technique as Soulbringer Modern, and touches only two renderer calls: `CreateTexture` and `OverWriteTexture`.
- Replacement textures are found by an **FNV-1a 64-bit hash** of the pixels the game uploads, and stored as raw files: `hd\<hash>.raw` (8-bit) and `hd_b16\<hash>.raw` (16-bit). Its pack holds 3,220 textures, 5.1 GB.
- The two mods cannot be installed together (both are the game's `D3d7Lib.dll`). Soulbringer Modern will **read the same pack format**, so a player can use the Nexus pack with Soulbringer Modern. The pack itself is never bundled (it is derived from the game's art, and has no licence).
- Its shortcomings, which this plan fixes: memory that only grows (a 32-bit game has 2 GB), a 16× buffer per texture slot, a software upscale that the renderer already does, the font pages enlarged too, and 5-bit colour with 1-bit transparency.

---

## 2. The Nexus mod, analysed (2026-12-01)

Read only: its files were inspected and its DLL disassembled (`llvm-objdump`); nothing was run. No code is taken from it: this section describes its behaviour, and Soulbringer Modern's implementation is written from this description and our own renderer notes ([`RENDERER_API.md`](RENDERER_API.md)).

### 2.0 The mod

**"HD Textures"** by **HelloKittyDeathMachine** on Nexus Mods: https://www.nexusmods.com/soulbringer/mods/2 (credited and linked in the README).

### 2.1 Files

| File | What it is |
|---|---|
| `d3d7lib.dll` | the proxy, 134,144 bytes, SHA-256 `464c4f1cc03a0f4ff87c800c5d17f2cfd22eba42833d120ffb16edbe9c873e09`; MSVC build, C runtime linked in statically (imports only `KERNEL32`), declares Windows 6.0 (Vista) |
| `d3d7lib_orig.dll` | the game's original renderer, byte-identical to ours (SHA-256 `a76cdfb7…`, the hash in README.md) |
| `hd\*.raw` | 1,326 files, 1,048,576 bytes each = 1024 × 1024 × 8-bit **palette indices** (one file looked at uses 87 distinct values) |
| `hd_b16\*.raw` | 1,894 files, 2,097,152 bytes each = 1024 × 1024 × 16-bit (95 % of the pixels of one file have the top bit set: A1R5G5B5) |
| `README.txt` | one line: copy the files into the Steam game folder. No licence, no author's notes |

File names are the hash as 16 lower-case hex digits (`%016llx`). The DLL logs to `d3d7proxy.log`.

### 2.2 How it works

All other 74 renderer exports are forwarded straight to `d3d7lib_orig.dll` (export forwarders). It loads the original itself to call `CreateTexture` and `OverWriteTexture`.

**`CreateTexture(slot, desc)`**: for slots below 256 whose description has a width and height of 1–256:
1. It keeps a copy of the description (`desc+0` … `+0x38`) in its own table of 256 slots.
2. Bytes per pixel from the source format code `desc+0xC` (highest set bit + 1, looked up in a table identical to the renderer's own at `orig+0x2060C`): code 1 (8-bit indices) = 1, code 4 (A1R5G5B5) = 2. Any other format is passed through unchanged.
3. For 1 or 2 bytes per pixel: **width and height × 4** in its copy, a buffer of `w × h × bpp × 16` bytes allocated for that slot (kept for the whole session), and the original called with the enlarged copy. The log line always says "-> 1024x1024", whatever the real size.

**`OverWriteTexture(slot, arg2, pixels)`** for an enlarged slot:
1. Hash: FNV-1a 64 (offset basis `0xcbf29ce484222325`, prime `0x100000001b3`, byte by byte: `h ^= b; h *= prime`) over the **original-size** source, `w × h × bpp` bytes, inside an exception handler (a read fault gives hash 0).
2. File name: `<folder of the proxy DLL>\hd\<hash>.raw` for 1 byte per pixel, `...\hd_b16\<hash>.raw` for 2.
3. A linked list of every file loaded so far is searched by name (string compare, linear). Not found there: the file is opened, read whole, and **added to the list for the rest of the session** (never freed).
4. If the file's size equals the enlarged size, it is copied into the slot's buffer ("HD"). Otherwise the original is **enlarged 4× with nearest sampling** in software into the same buffer ("UPSAMPLE").
5. The original `OverWriteTexture` is called with the slot's buffer.

A critical section guards the list. `DestroyAllTextures` is forwarded without touching its table.

### 2.3 What it proves

- **The original renderer takes 1024 × 1024 textures** for the game's ordinary slots (8-bit and 16-bit sources), and draws them with the game's unchanged texture coordinates (they are fractions: RENDERER_API "Textures").
- **The hash of the uploaded pixels is a stable name** for a texture across sessions and installs (the pack works for its users).
- Nothing else in the game needs changing: no code patches, only the two calls.

Our own work had shown parts of this already: the font pages at 512² and 1024² (HD_FONTS_PLAN), and our 1024² A8R8G8B8 slot `0xF0` for the EAX message.

### 2.4 What the pack covers (checked 2026-12-01, offline)

Each texture file in the game's `data\` folder was hashed with FNV-1a 64 and looked up among the pack's file names (read only; scripts in the scratchpad, nothing committed):

| Game files | Count | In the pack | What they are |
|---|---|---|---|
| `*.b16` (256 × 256, 16-bit, 131,072 bytes) | 515 | **509** | full-screen menus in 6 tiles (main menu `fe`, options `opt`, inventory `inv`, journal `qst`, map, trading `trd`, `exa`, `mac`, `nco`; save/load `ls` 4 of 6 tiles), **the gameplay HUD** (texture pages `tpage65`–`77`: the bottom bar's gold piping and orbs, bulbs, buttons), item pictures, sprite pages `tpage85`–`91` |
| `*.bin` (256 × 256, 8-bit, 65,536 bytes) | 568 | 80 | world and sprite texture pages (`tpage0`–`64`, `82`–`95`), the map (`ea*`), `el*`, `sec*`, `uihex`. Not covered: the 8-bit copies of the menus (the 16-bit ones are used at high resolution), unused purple placeholder pages (`tpage100`–`127`) |

So: **yes, the pack upscales the menus and the HUD**, not just the world. Hashing the file gives exactly the pack's name, so the game uploads these files unchanged, and Soulbringer Modern's lookup will find them. The HD versions are real upscales (smooth edges and gradients; some invented fine detail on the HUD's twisted gold bars), not enlarged pixels. The pack's other ~2,630 files match nothing in `data\`, and **not the raw contents of `levels\` either**: every file there that is a multiple of 32 KB was hashed at every 32 KB step as an 8-bit and a 16-bit 256² texture, and gave 1 match in all. So the level textures are stored in another form (most likely the ~3,800 `.ty7` files, not decoded yet) and turned into pixels by the game before the upload: they can only be captured **when the game uploads them** (section 4.7, and [`OWN_TEXTURE_PACK_PLAN.md`](OWN_TEXTURE_PACK_PLAN.md)).

**No fonts in the pack.** None of the four font pages (`SBM_fontpage_4E`–`51_256x256x1.raw`, dumped by our font probe) has a pack file, and none of the pack's 86 mostly-transparent 8-bit textures looks like a font page (the only one with letters is a world texture of carved runes). With the Nexus mod the font slots are still enlarged 4× (they are 8-bit 256² slots) and filled by its nearest 4× upscale: the letters look exactly like the original pixel fonts, at the original size on screen. Soulbringer Modern's HD fonts (redrawn letters, text laid out larger by the game) do not depend on the texture pack, and the HD texture work must keep excluding the font slots (section 4.1).

### 2.5 Its shortcomings

| # | Problem | Effect |
|---|---|---|
| 1 | **The file cache never shrinks.** Every HD file uploaded once stays in memory until the game quits | Memory grows with every new place visited. The game is 32-bit and not large-address-aware: 2 GB in all. The pack is 5.1 GB, so a long session can run out of memory (a crash, or textures failing to load) |
| 2 | **Every eligible slot is enlarged**, with or without an HD file for it | ~109 slots × 2 MB of surface at 1024² A1R5G5B5 ≈ 218 MB system memory, plus the video-memory copies, whether the pack covers them or not |
| 3 | **A 16× buffer per slot**, kept all session | another 1–2 MB per slot, ≈ 110–220 MB, though uploads happen one at a time and one buffer would do |
| 4 | **Software upscale of every texture without an HD file** | wasted time and memory: nearest 4× looks exactly like the original. The renderer already expands a smaller source to its surface size with nearest sampling (`0x1000F880`) |
| 5 | **The font pages (slots `0x4E`–`0x51`) are enlarged too**, by nearest 4× | in Soulbringer Modern those slots belong to the HD fonts; doing both would break them |
| 6 | **5-bit colour, 1-bit alpha.** The renderer turns every game texture into an A1R5G5B5 surface, and `hd\` files are indices into the game's 256-colour palette | HD art shows banding and hard, jagged transparent edges, at any size |
| 7 | Linear search of the loaded files by name on every upload | gets slower as the list grows |
| 8 | No way to make new textures: no dump of the game's textures, no converter | the pack can't be extended or checked without the author's own tools |
| 9 | Hash 0 after a read fault becomes a file name like any other; file sizes other than the exact one are silently ignored; the log claims 1024 × 1024 for every slot | harder to diagnose |
| 10 | It replaces `D3d7Lib.dll` | it can't be combined with Soulbringer Modern (or the other way round) |

---

## 3. What we know about the game's textures (our own findings)

From RENDERER_API.md and the font work (sessions 2026-11-22 to 11-28, the user's PC with DDrawCompat):

- **The game creates its textures once, at start-up**: ~113 `CreateTexture` calls between `BeginTextureCreation` and `EndTextureCreation`, all 256 × 256, before the first frame. Later it **re-uploads new pictures into the same slots** with `OverWriteTexture` as screens and places change (material handles are reused between screens). Not yet measured: whether a level change ever creates slots again (`DestroyAllTextures` was only seen at shutdown).
- **A slot's surface size is fixed when it is created.** The cached video-memory copy is assigned at `EndTextureCreation`, so a slot can't simply be recreated larger later in the game. Consequence: the decision "enlarged or not" is per slot, at start-up, before any picture is known.
- `CreateTexture(slot, desc)`: `desc+4` width, `+8` height, `+0xC` **source** format code (1 = 8-bit palette indices, 4 = A1R5G5B5), `+0x10` requested **surface** format code (4), `+0x30` size flags (`0x20` doubles, `0x80` clamps ≥ 512 to 256), `+0x34` palette.
- `OverWriteTexture(slot, 0, pixels)`: the renderer locks the surface, **expands the source to the surface size with nearest sampling if they differ**, converts the format, unlocks, and refreshes the video-memory copy with `IDirect3DDevice7::Load`. The source size it uses comes from the slot record (`+0` width, `+4` height), set from the description at creation.
- Every game slot (code 1 and code 4 sources) is an **A1R5G5B5** surface in **system memory**, plus a video-memory copy for drawing.
- The renderer offers **A8R8G8B8** (code 0x80) and **A4R4G4B4** (0x2) surfaces too, and lists DXT1–DXT5 (no converter in the renderer). Our font pages and the EAX slot are A8R8G8B8: created with code 0x80 and written straight into the surface, then `Load`ed (`fpg_write_pixels`), because the renderer's own conversion keeps 1-bit alpha even from a 32-bit source.

---

## 4. Design for Soulbringer Modern

### 4.1 Principles

1. **Compatible with the Nexus pack**: same folders, names, hash, formats. A player puts `hd\` and `hd_b16\` into the game folder (next to `SoulbringeVCnoeax.exe`) and it works.
2. **Pay only for what is used**: no software upscale; a bounded cache; slots the pack never covers stay at their original size where that can be known.
3. **Leave Soulbringer Modern's own slots alone**: font pages `0x4E`–`0x51` and `0xF0` are never touched.
4. **Same rules as the rest of the proxy**: no C runtime, settings in the ini, everything logged with `Log=1`, offline tests with mutation checks, and nothing patched in the game's code.

### 4.2 Settings

A new section, following the ini rules in CLAUDE.md:

```ini
[Textures]
; Replacement textures from hd\ and hd_b16\ in the game folder
; (the format of the Nexus Mods HD texture pack). 1 = on, 0 = off.
; Menus and HUD: full-screen menus, the HUD, item pictures, the cursor.
Interface=1
; Everything else: the world, characters, effects, the inventory's 3D item models.
World=1
; Memory for HD files kept between uploads, in MB (0 = read each file when needed).
CacheMB=64
```

**Where the pack goes** (user, 2026-12-01, after phase 1): by default `HDTextures\` in the game folder, shipped in the zip with a README, holding the pack in its own layout (`HDTextures\hd\`, `HDTextures\hd_b16\`, unchanged for compatibility); `[Textures] PackDir` overrides.

Two switches (user, 2026-12-01): HD menus and HUD can be had without HD world textures, and the other way round. Both off = the feature is off (no slot enlarged, no file read). Without a pack in the game folder both do nothing. How a texture is sorted into one or the other: section 4.3a.

Developer switches in `[Debug]`: `TextureLog=1` (one line per upload: slot, format, hash, HD/original), `TextureDump=1` (section 4.7), `TextureReserveMB` (section 4.5). `Stock=1` turns HD textures off like every other enhancement. Nothing else is needed for players: no folder setting (the pack lives where the Nexus mod puts it).

### 4.3 Start-up: which slots get enlarged

At `CreateTexture`, a slot is a candidate when: slot is not ours (`0x4E`–`0x51`, `0xF0`), width and height 1–256, source code 1 or 4, `[Textures] Interface=1` or `World=1`, and the pack folders exist. Without a pack, nothing changes at all (zero cost).

The open question is which candidates to enlarge, because the picture a slot will hold is not known yet (section 3). Three options, decided by the measuring build (phase 0):

- **A. Every candidate, like the Nexus mod.** Simple and proven. Costs ~218 MB of system memory at 4× (2 MB per slot) plus the video copies (whether those count against the 2 GB is measured in phase 0). Never past the reserve of section 4.5.
- **B. Only slots that ever receive an HD texture**, learnt from a slot map file the proxy writes after each session (`SoulbringerModern\texture_slots.txt`: slot number → it got an HD file). The first session runs as A; later ones enlarge only the slots listed. Saves memory if the pack covers only part of the slots; risk: a slot first used for HD in a new area keeps its original size until the next start.
- **C. Per-upload source size.** Enlarge every candidate's *surface*, but for an upload without an HD file set the slot record's source size back to the original (`+0`/`+4`), so the renderer's own nearest expansion fills the surface and no 16× buffer or software upscale is needed; for an HD upload set it to the enlarged size. Saves the CPU work and buffers, not the surface memory. Needs a write into the original renderer's slot record (data, not code), verified like our other patches (record consistent, sizes as expected) and restored after each call.

Plan: **A + C** for phase 1 (the same picture as the Nexus mod, no upscale, no per-slot buffers), then **B + C as the default from phase 2** (memory, section 4.5): the first session enlarges every candidate and records which slots got an HD texture, later sessions enlarge only those. With only `Interface=1` that is likely a few dozen slots.

### 4.3a Menus and HUD vs everything else

At an upload the proxy sees only pixels and a slot number, not the file they came from, and a slot holds different pictures over time (section 3). So each texture is sorted by its **hash**:

- **A list of the interface textures' hashes**, shipped as `SoulbringerModern\textures_interface.txt` (one 16-digit hash per line, with a comment naming the game file; hashes and file names only, no game data, so it can be committed). A hash in the list is "Interface", any other is "World". A texture the list doesn't know is therefore treated as world: at worst a menu texture stays original with `World=0`, nothing breaks.
- **Made by a tool** (`tools/texture_classes.py`, phase 0) from the game's own files: hash every texture in `data\` (as done in section 2.4) and sort by name: the six-tile screens (`fe`, `opt`, `inv`, `qst`, `map`, `trd`, `ls`, `exa`, `mac`, `nco`, …), the HUD pages (`tpage65`–`77` and the HUD sprite pages), item pictures, cursor, portraits. Run once on the user's game; GOG and Steam ship the same files (README), so one list serves both.
- **Checked against how the game draws them.** The proxy already sorts every draw into flat 2D UI (`rhw` ≈ 1: menus, HUD, sprites, cursor) and 3D (the world, `rhw` < 0.1; the inventory's 3D item models, `rhw` ≈ 0.333, RENDERER_API "Drawing model"), and each draw names its material, i.e. its slot. The measuring build records, per uploaded hash, whether the slot was drawn as 2D UI or 3D while it held that picture (`texture class:` log lines). `tools/texture_classes.py --log` compares that with the name-based list and reports differences: textures drawn as UI but missing from the list, or listed but only seen in 3D. The list is fixed by hand where they disagree.
- **Rule for mixed cases:** a picture drawn both flat and in 3D belongs to "Interface" if it is ever drawn flat (it is what the player reads in a menu or the HUD). The inventory's 3D item models use world textures and count as "World".

At an upload: hash → class → if that class's switch is off, the original is uploaded (option C: at original size, the renderer enlarges it with nearest sampling) and no file is looked up.

### 4.4 Upload: finding and using an HD file

At `OverWriteTexture` for an enlarged slot:
1. Hash the original-size source with FNV-1a 64, as the Nexus mod does (section 2.2), inside a guarded read (`IsBadReadPtr` first, like the rest of the proxy). A failed read: upload the original unchanged, log it; never look up hash 0.
2. Class (section 4.3a): if `Interface` or `World` (whichever it is) is off, upload the original (step 5).
3. Look up `hd\<hash>.raw` (1 byte per pixel) or `hd_b16\<hash>.raw` (2) in the game folder. First an **index**: at start-up the proxy lists both folders once (`FindFirstFileA`/`FindNextFileA`) into a sorted table of 64-bit hashes (3,220 entries = 26 KB), so a texture without an HD file costs one binary search, no file system access.
4. HD file found: read it (or take it from the cache), check its size is exactly 16 × the original (4× each way); then pass **the file's data directly** to the original `OverWriteTexture` (no copy into a per-slot buffer). Any other size: logged once, original used (step 5).
5. No HD file, or the class switched off: option C (section 4.3): original size in the slot record, the original pixels passed unchanged.

Only one upload runs at a time (everything is on the game's main thread, CLAUDE.md), so a file is always read into one of the fixed blocks of section 4.5, never into fresh memory.

### 4.5 Memory: fixed, bounded, and never the cause of a crash

The goal (user, 2026-12-01): **long sessions must not run out of memory because of HD textures.** The game is 32-bit with 2 GB of address space (not large-address-aware), so two things can end a session: running out of memory, and **fragmentation** (enough memory free in total, but no single free block large enough for the next 2 MB surface or file). The Nexus mod risks both: it allocates every file it reads and never frees them. The rules below make our use fixed after start-up.

**Rule 1: everything is allocated once, at start-up, at a fixed size.** No allocation per upload and no growth during play, so nothing accumulates and nothing fragments the address space over hours:
- the **pack index**: 8 bytes per pack file (3,220 files ≈ 26 KB);
- the **file pool**: `CacheMB` divided into equal blocks of the largest file size (2 MB for `hd\`/`hd_b16\`, 4 MB for `hd_32\`), reserved and committed in one piece with `VirtualAlloc`. Files are read into a free block or replace the least recently used one. `CacheMB=0` still gets **one** block: the read buffer;
- the **enlarged slot surfaces**, which the renderer allocates when the game creates its textures at start-up (section 3). After that no slot grows. If phase 0 finds the game creating slots later (open question 1), those get their original size unless the budget below allows more.

**Rule 2: a budget checked before anything is enlarged.** At the first `CreateTexture` the proxy walks the address space (`VirtualQuery`) and notes the total free space and the largest free block. It then enlarges slots one by one, counting each surface (2 MB at 1024² 16-bit, 4 MB at 32-bit), plus the file pool, and stops when the estimated free space after the game's own needs would fall below a **reserve** (`[Textures] ReserveMB`, default 768 MB to start with, tuned in phase 0 from the measured peak of a normal session). Slots not enlarged keep working at their original size; the log says `textures: limited by memory, N of M slots enlarged`. The order: interface slots first (the slot map, option B), then the rest.

**Rule 3: fail soft.** Any failure (pool block not available, file read error, wrong size, address-space check failing) uploads the original texture. HD textures can be missing; they can't be the reason the game stops.

**Rule 4: only what is used costs memory.**
- Option C: an upload without an HD file goes in at its original size and needs no buffer (the renderer enlarges it inside the surface it already has).
- **Option B becomes the default once a slot map exists** (phase 2): the first session enlarges every candidate (A), records which slots ever received an HD texture, and later sessions enlarge only those. With `Interface=1 World=0` that is likely a few dozen slots instead of ~109. A slot that gets an HD texture for the first time in a later area shows the original until the next start (logged, added to the map).
- Full colour (phase 3) doubles a surface: only for slots that actually receive a 32-bit file, inside the same budget.

**Rule 5: measured, not guessed.**
- Phase 0 measures what we can't know from reading code: whether the **video-memory copies** of the slots also take address space inside the game process (that depends on the driver and DDrawCompat: compare the free address space at start-up with all slots at 1× vs 4×); whether the renderer's own **conversion buffer** (`0x1000F9D0` decodes into an intermediate buffer) is allocated per upload at the enlarged size and freed again (free space before and after a few hundred uploads); and the game's own peak in a normal session.
- With `Log=1`, a `memory:` line every 60 seconds and at each area change: our pool use, slots enlarged, total surface estimate, the process's free space and largest free block. `tools/sbm_log.py` plots it, so a slow leak shows as a line that keeps sinking.

**Cache size.** `CacheMB` default **64** (32 blocks of 2 MB) until phase 0 shows how often the game uploads the same picture again. If uploads happen only when a screen or area loads, reading 1–2 MB from disk each time is fast (cached by Windows anyway) and the default can go lower; if the same pictures come back often, 64 MB keeps them.

**Unload.** The renderer DLL is loaded twice (CLAUDE.md safety rules): nothing is allocated in the first (hardware-check) load; everything is freed in `DllMain` detach, and the per-slot state is reset at `DestroyAllTextures`.

| What | Nexus mod | Soulbringer Modern |
|---|---|---|
| Loaded HD files | every one ever used, kept until quit (grows without limit; the pack is 5.1 GB) | fixed pool, `CacheMB` (64 MB default) |
| Per-slot buffers | 1–2 MB × every eligible slot (≈110–220 MB) | none |
| Enlarged surfaces | every eligible slot (≈218 MB) | first session all, then only slots that get HD; never past the reserve |
| Uploads without HD | software 4× copy into the slot buffer | original passed through, no memory |
| Allocations during play | one per new file | none |
| Out of memory | crash or missing textures | original textures, logged |

### 4.6 Better colour (phase 3)

Fixes shortcoming 6. For an enlarged slot, request an **A8R8G8B8** surface (code 0x80) instead of A1R5G5B5, and write the HD pixels straight into it, then `Load` it into the video copy, as the HD fonts and the EAX message already do (`fpg_write_pixels`). Then:
- `hd\` (8-bit) files: converted through the game's global palette (`SetGlobalPalette`, 256 × RGB) at full 8-bit colour, index 0 transparent as now.
- `hd_b16\` files: expanded from A1R5G5B5 to 8 bits per channel (no gain in the colours, but the same path).
- A new, optional folder `hd_32\<hash>.raw` (1024² × 32-bit A8R8G8B8, 4 MB) or `.png` for packs made at full colour with soft transparency. PNG through Windows' own decoder (WIC) needs COM at run time; plain raw first.
- Uploads *without* an HD file into such a slot: the renderer's own conversion into A8R8G8B8 (it has a converter for every source code to 0x80), still 1-bit alpha, which is what the game has now.
- Cost: twice the surface memory (4 MB per slot at 1024²). With option A that is ~436 MB for all candidates: decided after phase 0, probably only for slots that actually get a 32-bit HD file (option B's slot map).

### 4.7 Making textures (phase 4)

Fixes shortcoming 8, and is the groundwork for HUD skins (ROADMAP "Later").
- `[Debug] TextureDump=1`: every distinct original upload is written once to `SoulbringerModern\texture_dump\<hash>.raw` with a small text line per texture (slot, size, format, first seen where) and the global palette (`palette.raw`). The dump contains game art: it stays on the player's PC and is never committed (same rule as the font dumps).
- `tools/texture_tool.py`: raw → PNG (through the palette for 8-bit, A1R5G5B5 for 16-bit) for viewing and editing; PNG → `hd\`/`hd_b16\`/`hd_32\` raw at 4× (8-bit by nearest palette match, 16-bit by truncation as the renderer does, 32-bit as is); a check of a pack folder (sizes, names, coverage against a dump).
- With that, anyone can check which textures a pack covers and make new ones.
- Building a complete pack of our own from these (capture, upscale, convert, review), in case the Nexus pack ever disappears: [`OWN_TEXTURE_PACK_PLAN.md`](OWN_TEXTURE_PACK_PLAN.md). The dump is needed there early (its phase 2, during the user's playthrough), so it may be built before phases 1–3 here.

### 4.8 What stays the same

- The game's texture coordinates, materials and draw calls: untouched (fractions, so the size doesn't matter).
- Textures that are not 8-bit or 16-bit sources, or larger than 256: passed through, as in the Nexus mod.
- The mod's other features: the HUD layout, text and fonts don't look at texture contents (except the font slots, which are excluded).

---

## 5. Limits and risks

| Risk | What we do |
|---|---|
| 2 GB address space, fragmentation over long sessions | section 4.5: all memory allocated once at start-up at a fixed size, a reserve checked before slots are enlarged, option B by default, fail soft, `memory:` log lines and a soak test (phase 2). The 4 GB route is only written up ([`LARGE_ADDRESS_AWARE.md`](LARGE_ADDRESS_AWARE.md)) |
| The Direct3D 7 device's maximum texture size (not yet measured; modern cards support 16384, but what DDrawCompat's D3D7 path reports is unknown) | phase 0 logs it; 4× (1024²) is proven to work on the Nexus mod's users' PCs |
| Bigger than 4× (2048²): the renderer's size routine (`0x1000F800`) clamps ≥ 512 to 256 when flag `0x80` is set; above 1024 untested | **section 9** (2026-12-02): a 4096² pack is announced; any scale recognised (L1), a size ceiling with averaging (L2), compressed above 1024² (L3), offline conversion (L4); a 2048² slot still to test |
| Hash differences (if our hash of an upload doesn't match the pack's name for the same picture) | phase 0 checks: share of uploads whose hash is in the pack index must be well above zero in an area the pack covers |
| A slot whose picture changes every frame (animation, video) would be hashed every frame | phase 0 counts uploads per slot per second; a slot uploaded more than a few times a second is excluded (logged) |
| The player has the Nexus DLL installed | `install.bat` already handles it: an existing `D3d7Lib_orig.dll` counts as the backed-up original (it is byte-identical), and our DLL replaces their proxy. The pack folders stay and keep working. Installing the Nexus mod again later replaces ours: the README says so |
| Video memory on the GPU (~218 MB more at 4×) | not a concern on any card that runs Windows 10 |
| Steam/GOG file checks | nothing of the game is changed by this feature |

---

## 6. Phases

| Phase | What | Exit check |
|---|---|---|
| **0. Measuring build** (log only, nothing changed). **Done 2026-12-01** (two sessions, results in section 6a): `src/texture_log.inc` (`[Debug] TextureLog`, `TextureDump`), `tools/texture_classes.py` (`--log`, `--pack`: the pack needn't be in the game folder) | Per upload: slot, source format, size, FNV-1a hash, in the pack or not; uploads per slot over time; `DestroyAllTextures`/`CreateTexture` after start-up; D3D7 maximum texture size; largest free address block at start-up, after loading a save and after a few areas; whether the slots' video-memory copies and the renderer's conversion buffer take address space (section 4.5 rule 5); per hash, drawn as 2D UI or 3D (`texture class:` lines). Offline: `tools/texture_classes.py` makes `textures_interface.txt` from the game's file names | One session with the pack in the game folder: hashes match the pack (coverage per area), upload counts known, memory headroom known, the interface list agrees with what was drawn as UI (differences fixed by hand); options A/B, the cache default and the reserve decided with the user |
| **1. Parity with the Nexus mod**. **Done 2026-12-01** (sessions 19836 and 28236: 109 slots enlarged, HD menus, HUD and world, no file errors; section 6b): `src/texture_hd.inc`. Changed from the plan: uploads without an HD file are enlarged in software into one shared 2 MB buffer instead of option C (phase 0 showed the renderer does not enlarge square slots by itself, and the record write is untested); the reserve check of section 4.5 rule 2 is already in (`[Textures] ReserveMB`, default 384: the game used ~110 MB after its texture creation in both sessions); the file pool is fixed at start-up; `[Textures] PackDir` for a pack outside the game folder | Option A (every candidate 4×), section 4.4 lookups with the index, file data passed directly, option C for uploads without HD, font slots and `0xF0` excluded, `[Textures] Interface` / `World` with the interface list (section 4.3a), `CacheMB` | In game: the same HD textures as with the Nexus mod (screenshots side by side at the jetty, Allis's shack, a town, menus), HD fonts unchanged; `Interface=1 World=0` gives HD menus and HUD over the original world, `Interface=0 World=1` the other way round, both off = the original game; no crash over a long session; memory peak logged and below the Nexus mod's |
| **2. Memory**. **Mostly built 2026-12-01**: the fixed file pool, the reserve check, fail-soft paths, `memory:` lines, and (new, not in the plan) compression. **Dropped:** the slot map (option B): 106 of 108 slots used got an HD texture at some point, so it would save ~2 slots. **Open:** the soak test, the forced low-memory session, the plot in `tools/sbm_log.py` | Section 4.5 in full: fixed file pool with least-recently-used replacement, the reserve check before enlarging, the slot map (option B) as the default, fail-soft paths, `memory:` lines and a plot in `tools/sbm_log.py` | **Soak test:** a session of 2+ hours (several areas, menus, conversations, saves and loads, alt-tab), the free address space flat after the first visit to each area, no allocation by the proxy after start-up (counted in the log), no crash. Plus a forced low-memory session (`TextureReserveMB` set very high) showing the limited mode and the originals |
| **2b. Compressed HD textures (DXT1)** (not in the original plan). **Built 2026-12-01; on by default since 2026-12-03** (user, after the DXWrapper runs in 9.11; `[Textures] Compress=0` for uncompressed): HD slots created as DXT1, every upload compressed and written by us (`src/texture_dxt.inc`), the renderer's own upload skipped; the pool holds compressed textures (512 KB). Results: ~0.5 MB per slot instead of ~4 MB (free in play ~900 MB instead of ~513 MB), a new texture ~5-7 ms, a pool hit ~0.2 ms, no visible difference in the side-by-side test. **Next:** more play-testing (transparent edges, alt-tab, long sessions); optionally pre-compressed pack files (`hd_dxt\`, made by a tool) so nothing is compressed at load time | The user, after more testing, decides whether it becomes the default |
| **2c. Larger packs** (2026-12-02, section 9.5): L1 any scale (4×/8×/16× from the file size), L2 `[Textures] MaxSize` ceiling with averaging, L3 DXT1 above 1024², L4 offline conversion, L5 4 GB (optional). **Not built** | a 2048² and a 4096² test file load at the ceiling; memory per slot under DXWrapper measured (9.4) |
| **2d. Compression quality** (2026-12-02, section 9.8): Q1 measure, Q2 better DXT1 encoder, Q3 interface uncompressed / world DXT1, Q4 quality gate. **Not built** | Q1's numbers over the Nexus pack; Q2 lowers the error on every texture in them |
| **2e. Graphics-card-only HD textures** (2026-12-02, sections 9.9, 9.11): G0a `D3d9to9Ex` test (ini only), G0 measure (`TextureVramTest`), G1 small slot + large cache texture, G2 restore after alt-tab, G3 budget by video memory. **Not built** | G0: process cost of a video-memory-only 2048² texture under DXWrapper, desktop and laptop |
| **2f. Integrated graphics / lower-end PCs** (user, 2026-12-02, section 9.10): P0 laptop baseline, P1 `[Textures] Quality=Auto` profiles, P2 README note, P3 read-ahead thread, P4 size to the screen / mip levels, P5 our own cost. **Not built** | P0 numbers on the user's Intel laptop; Auto picks Low there and logs why |
| **3. Full colour** | A8R8G8B8 surfaces for HD slots, palette conversion, `hd_32\` | 8-bit and 16-bit pack textures look the same or better (no change in colours expected for 16-bit), 32-bit test texture with soft alpha drawn correctly |
| **4. Tools** | `TextureDump`, `tools/texture_tool.py` (the dump can come earlier: OWN_TEXTURE_PACK_PLAN phase 2) | dump → PNG → back to a pack file that the game loads |
| **5. Release** | README (where to get the pack, credit to its author, the two mods can't be combined), CHANGELOG, ini comments, tests/README checklist | the usual release steps |

### 6a. Phase 0 results: first session (2026-12-01, pid 24740, 15 minutes, 3840 × 2160, DDrawCompat)

| What | Measured |
|---|---|
| Slots | 113 created at start-up, all ordinary 8-bit or 16-bit 256²; **none created later**; none uploaded more than 3 times in a second (no animated slots) |
| Uploads | 745 uploads, **378 distinct textures** (149 8-bit, 229 16-bit); **367 repeats** (half of all uploads bring back a picture seen before) |
| **Hashes vs the Nexus pack** | **333 of 378 in the pack (88 %)**: 8-bit 136 of 149, 16-bit 197 of 229. The in-game hash is the pack's name: the lookup works |
| Direct3D 7 device (DDrawCompat) | textures 1 × 1 up to **16384 × 16384**, aspect ratio up to 16384, no power-of-two or square-only rule |
| Palettes | one palette for every 8-bit texture of the session |
| Draw classes | 71 textures drawn flat only, 98 world only, the rest mixed; `tpage65`-`72` are world effects (glows, fire), not HUD: only `tpage73`-`77` are the HUD bar; `tpage71` is drawn flat. 78 of the textures seen come from no file in `data\` (built at load time) |
| Draw functions | `AddTri` (89 million calls) and `AddTriToOrderTable` (about 1 million, the depth-sorted 3D list; counted as world since this build, which the first session lacked: ~200 textures were drawn only there) |
| Dump | 378 textures and 1 palette, 39 MB; every file hashes back to its name |

**Memory** (`memory:` lines; free address space of the 2 GB, largest free block):

| When | Free | Largest block |
|---|---|---|
| `BeginTextureCreation` | 1151 MB (committed 767) | 960 MB |
| `EndTextureCreation` (113 system-memory surfaces made) | 1119 MB (committed **+30 MB**) | 928 MB |
| the call after (their video-memory copies made) | 1082 MB (committed **+18 MB**) | 891 MB |
| during play, 15 minutes, every 60 s and after each upload burst | 1041-1050 MB, flat | 840-849 MB |

The second session (pid 2280, 16 minutes) gave the same committed steps (+30 MB, +18 MB) but a free-space drop of only 4 MB at the copies (the first session's 37 MB was mostly the heap reserving address space, which varies from run to run): **committed memory is the measure to use**.

What it means (corrected after the second session; a first reading that put 4× at ~1.1 GB counted our font pages as game slots):
- The +30 MB of surfaces are **our 4 HD font pages** (1024² × 32-bit = 4 MB each, 16 MB) plus **the game's 109 ordinary slots: 13.6 MB, exactly their pixels** (256² × 16-bit = 128 KB each, no overhead).
- The video-memory copies add up to 18 MB inside the game's process. How much of it is the font pages' copies (16 MB if they are inside too) and how much the ordinary slots' is not separable from these lines; so an enlarged slot costs its surface and **up to** as much again for its copy.
- **At 4× every ordinary slot**: 109 × 2 MB = 218 MB of surfaces, and between ~0 and 218 MB of copies: **218-436 MB**, against ~1,040 MB free during play. It fits, with 600 MB or more left. Full colour (phase 3) doubles that: 436-872 MB, which would be tight: there, only the slots that get an HD texture (option B) and the reserve (section 4.5 rule 2) matter.
- Phase 1 measures the real number itself: its `memory:` lines around the texture creation show what the enlarged slots cost.
- The game itself does not leak: free memory stayed flat in both sessions.
- Half the uploads are repeats: a cache of recently used HD files saves reading them again (the 64 MB default holds 32 16-bit textures).

**Second session** (pid 2280, with the `AddTriToOrderTable` classes): 715 uploads, 335 distinct, 380 repeats; 238 textures now classified (78 flat, 156 world, 4 mixed). Both sessions together: **414 distinct textures, 369 in the Nexus pack (89 %)**; 8-bit 155 of 168, 16-bit 214 of 246. The dump holds 414 textures.

**The renderer's double-size flag cannot enlarge a slot.** `TextureSizeTest` (desc `+0x30` bit `0x20`) had no effect in the second session (`surface 256` for every slot): the size routine `0x1000F800` returns a square power-of-two size unchanged and only doubles other sizes (RENDERER_API "Textures"). Every game slot is 256², so the flag does nothing; the setting was removed. Larger surfaces need a larger descriptor (as the font pages and the Nexus mod do), and option C's smaller source in a larger surface needs the record write described in section 4.3.

### 6b. Phase 1 session and the DXT1 test (2026-12-01)

- **Phase 1** (pid 19836, 29 minutes): 109 slots enlarged; each costs **~4 MB** of the game's address space (2 MB surface, plus a 2 MB video copy made in the process at its first upload); free memory during play **~513 MB, flat** (no leak). 1,292 HD uploads, 103 originals, no file errors. The session ended in a crash in the game's own `ai.dll` (`c0000005` at `0x32B54`, a stale object pointer in a conversation), the same crash as on 2026-11-20 before HD textures existed (DEVLOG).
- **DXT1** (`[Debug] TextureDxtTest`, pid 18888): the renderer accepts a DXT1 surface (FourCC `DXT1`, 512 KB at 1024²), our write and `Load` work, and it costs **~0.5 MB** in the process (+516 KB, nothing at the first upload) against ~4 MB. No visible difference at normal size (mean channel difference 1.9 of 255). **Next (phase 2): HD slots as DXT1**: 109 slots ~55 MB instead of ~436 MB, giving back ~380 MB.

- **`[Textures] Compress=1`** (experimental, off by default; pid 28236): free memory in play ~900 MB (largest block 663 MB); a new HD texture costs ~5-7 ms (compression), a pool hit ~0.2 ms; the renderer's own conversion (~4.7 ms per 256² upload without HD textures, 16x that for an uncompressed 1024² one) is skipped: loads faster than uncompressed HD and no slower than without HD.
- **The `ai.dll` crash** (`0x32B54`) also happens with HD textures off (pid 21892, the Guard Captain's conversation): the game's own bug, not HD textures (DEVLOG 2026-12-01).

---

## 7. Tests (offline, in `tests/replay/replay.py`)

- **FNV-1a 64**: the standard test vectors (`""` → `cbf29ce484222325`, `"a"` → `af63dc4c8601ec8c`), and a 64 KB buffer.
- **Index**: listing a fake `hd\`/`hd_b16\` folder (good names, upper-case, wrong length, wrong size, non-hex), lookups, `%016llx` formatting.
- **Slot choice**: font slots and `0xF0` never enlarged; sizes > 256, other formats passed through; no pack folder = no change at all; both switches off = no change at all (mutation: without the exclusion the font slots are enlarged).
- **Classes**: reading `textures_interface.txt` (comments, blank lines, bad lines, upper-case hashes); a listed hash is Interface, any other World; each of the four switch combinations uploads HD only for the classes switched on (mutation: ignoring the class uploads HD for both). The list file in the repo: well-formed, sorted, no duplicates (replay test).
- **Upload**: HD file of the right size used; wrong size → original; read fault → original, no lookup of hash 0; option C sets and restores the record size (fake record).
- **Cache**: budget kept, least recently used dropped first, `CacheMB=0` reads every time through its one block, everything freed on unload.
- **Memory stress**: 100,000 simulated uploads (random hashes, pack hits and misses, wrong sizes, read failures) through the upload path with a fake renderer: the proxy's allocation count stays at its start-up value and the pool never exceeds `CacheMB` (mutation: allocating per upload fails the test).
- **Budget**: with a fake address-space report, slots are enlarged in order until the reserve, then left original; interface slots first.
- **Converter** (phase 3): palette and A1R5G5B5 → A8R8G8B8 against hand-made pixels.
- Recorded data only (hashes, sizes, upload counts), never game pixels or pack files: tests that need them read the game folder through `SBM_GAME_DIR` and skip without it, as the font tests do.

---

## 8. Open questions

1. Does the game ever create texture slots after start-up (level change, video, credits)? Not in the first session (section 6a); a longer one (credits, videos) still to check.
2. How often is the same picture uploaded again? Half of all uploads (367 of 745, section 6a): the cache is worth having.
3. What maximum texture size does the D3D7 device report through DDrawCompat on the user's PC? 16384 x 16384, no power-of-two or square rule (section 6a). Under DXWrapper: not measured yet (section 9.4).
4. How much of the game does the Nexus pack cover? Partly answered (section 2.4): menus, HUD, item pictures and many texture pages from `data\`; the other ~2,630 files are textures the game builds at load time (level data), so their coverage is known only from a session with the measuring build. Who made it: HelloKittyDeathMachine (section 2.0; credited and linked in the README).
5. Are there game textures larger than 256² or in other formats that a pack would want to replace (the start-up list measured only 256² code 1 and code 4)?
6. Is option C's write into the renderer's slot record safe across the renderer's own reloads (`DestroyAllTextures`, alt-tab with lost surfaces)?
7. Interface or world: the conversation portraits, the loading screens, the map's terrain pages (`ea*`), the journal's illustrations? Decided with the user when the list is made (phase 0); the rule in section 4.3a (drawn flat = interface) gives the first answer.
8. What does an enlarged slot cost under DXWrapper (Direct3D 9) instead of DDrawCompat? Section 9.4.
9. The Nexus pack's 4096² update: file format, folder names, and whether a 1024 edition stays. Section 9.4.

---

## 9. Larger packs (4096²) and compression quality (review 2026-12-02)

Written 2026-12-02 after two questions from the user. Nothing built yet; this section is the plan for both.

1. **The Nexus pack's author plans an update with 4096 × 4096 textures** (16× the game's 256², against 4× today; user, from a conversation with the author). How does the loader scale with texture size, given the game's 2 GB?
2. **Compression quality**: `[Textures] Compress=1` (DXT1) is lossy. Is there a format that comes close to lossless, and can the current set-up be improved?

Short answers: a 4096 pack **does not load at all** with the current code, and even with the code fixed it **does not fit** in the game's memory at full size; **2048 compressed fits** (~220 MB for every slot) and is about the useful limit on a 4K screen. **No near-lossless compressed format is open to this game** (BC7 needs Direct3D 11); the gains left are a better DXT1 encoder, compressing offline, and keeping menus/HUD uncompressed.

### 9.1 How the loader is tied to 4× today

Everything in `src/texture_hd.inc` assumes a pack file is exactly 4× its source:

| Where | What it assumes | What a 4096² file does |
|---|---|---|
| `TH_K = 4` | the enlargement of every slot (descriptor ×4 in `th_create`) | the slot is created 1024² |
| `th_read(h, bpp, dst, n)` with `n = W × H × bpp` at 4× | the file is exactly n bytes | a 16 MB / 32 MB file fails the size check: "expected 1048576 / 2097152 bytes - original used" |
| `TH_BLOCK` = 2 MB | the largest file (1024² × 2) | the pool blocks and the read buffer are too small |
| `g_thUp[TH_BLOCK]` (static, 2 MB) | the original enlarged 4× in software | would have to be 32 MB of the DLL's own memory |
| `g_thDxtTmp[TH_BLOCK / 4]` (512 KB) | one compressed 1024² texture | 8 MB at 4096² |
| `th_budget(..., 4096 KB or 1024 KB per slot)` | ~4 MB uncompressed, ~0.5-1 MB compressed | 16× those |
| `dx_from_small(..., TH_K, ...)` | each 4×4 block of the enlarged original is one source pixel | fine for any k divisible by 4 |

**So a 4096 pack today fails silently:** every file is rejected for its size and every slot shows the game's own texture enlarged with nearest sampling (it looks exactly like the original; the log counts file errors). Nothing crashes. The first thing to build, whatever else is decided, is to **recognise the file's scale from its size** (4×, 8×, 16× of the source) and to say so in the log.

### 9.2 What each size costs

Facts this rests on (sections 6a, 6b; RENDERER_API "Textures"): the game uses ~109 ordinary 256² slots; **every slot surface is A1R5G5B5 (2 bytes per pixel), 8-bit sources too**; an uncompressed enlarged slot costs its surface plus **up to as much again** for its video copy inside the process (measured: ~4 MB per slot at 1024²); a DXT1 slot costs ~0.5 MB at 1024² (measured +516 KB, nothing at the first upload); free address space during play is **~1,040 MB** without HD textures, and the default reserve is **384 MB**, which leaves **~650 MB** for HD slots. All of this was measured under DDrawCompat (see 9.4).

| Scale (surface) | Uncompressed per slot | 109 slots | Slots that fit in ~650 MB | DXT1 per slot | 109 slots |
|---|---|---|---|---|---|
| 4× (1024²), today | 2 MB + up to 2 MB = ~4 MB | ~436 MB | all | ~0.5 MB | ~55 MB |
| 8× (2048²) | 8 + 8 = ~16 MB | ~1.7 GB | ~40 | ~2 MB | ~220 MB |
| 16× (4096²) | 32 + 32 = ~64 MB | ~7 GB | **~10** | ~8 MB | ~870 MB: **does not fit** |

The other costs grow with the pixel count as well (16× from 1024² to 4096²):

| | 1024² (measured) | 4096² (estimated, ×16) |
|---|---|---|
| Pack file | 1 MB (`hd\`), 2 MB (`hd_b16\`) | 16 MB, 32 MB; **~80 GB** for a pack with as many files as today's (1,326 + 1,894), if it keeps the raw format |
| Pool block (`CacheMB` 64) | 32 files | 2 files |
| Renderer's own conversion of an uncompressed upload | ~75 ms (16× the ~4.7 ms of a 256² upload) | **~1.2 s per texture** |
| Our DXT1 compression of a new texture | ~5-7 ms | **~80-110 ms** |
| Reading the file | a few ms | 32 MB per new texture (tens of ms on an SSD, far more on a hard disk) |

Area changes upload dozens of textures at once, so at 4096² the uncompressed path would stall for minutes and the compressed path for seconds. **4096² at load time is not workable in this process, whatever is done with memory.**

### 9.3 What the screen can show

How many screen pixels a texture pixel covers sets the useful size:
- **Menus** (full-screen 4:3 screens in 256² tiles): at 3840 × 2160 the 4:3 area is 2880 × 2160, 4.5× the game's 640 × 480, so a 256 tile covers ~1,150 screen pixels. **1024² is already ~0.9 texture pixels per screen pixel; 2048² is ~1.8×; 4096² ~3.6×.**
- **World**: the texture pages are atlases of many objects, each drawn far smaller than the whole page; a 1024² page already gives most objects more texture pixels than screen pixels.
- **No mipmaps**: every slot has **one level** (RENDERER_API: caps include mipmap, level count 1). A texture drawn smaller than it is gets point- or bilinear-sampled from the full size, which skips texture pixels: extra detail beyond the screen's does not show, and on moving world surfaces it can **shimmer**. Generating mip levels is not part of the renderer; adding them would mean writing every level ourselves (as with DXT1) and is untested.

So **2048² is about the useful limit at 4K**, and 4096² is most valuable as a **source**: averaged down to 2048², it gives cleaner textures than a pack made at 2048² directly.

### 9.4 Unknowns to measure first

1. **Memory under DXWrapper.** Every figure above is from DDrawCompat. DXWrapper (`Dd7to9`) draws through Direct3D 9 and may keep its own system-memory copies of surfaces inside the process (emulated surfaces, `D3DPOOL_MANAGED`-style copies). A session with `[Debug] TextureLog=1` and `Log=1` at 1× and at 4× (uncompressed and `Compress=1`) gives the per-slot cost under DXWrapper from the `memory:` lines. If it is higher, every table here gets worse.
2. **The device's texture limit under DXWrapper**: `TextureLog` logs it (16384 under DDrawCompat).
3. **Does the renderer accept a 2048² slot?** The size routine returns a square power-of-two size unchanged (RENDERER_API), and our slots never have the clamp flag `0x80`, so it should; untested above 1024².
4. **The new pack itself**: its file format (still raw `hd\` / `hd_b16\` at 4096²? PNG or DDS?), its folder names, and whether a 1024 edition stays available. Worth asking the author.

### 9.5 Plan for larger packs

In order; each step useful on its own.

| Step | What | Result |
|---|---|---|
| **L1. Any scale** | `th_read` accepts a file of 4×, 8× or 16× its source (from the size; anything else is an error, as now); the pool block, the read buffer and the budget follow the largest scale present in the pack index (listed once at start-up, so still no allocation during play) | a 2048² or 4096² pack is recognised and logged instead of silently ignored. **Built 2026-12-03** (9.14) |
| **L2. A size ceiling** | `[Textures] MaxSize` = 1024 (default) / 2048 / 4096: files above it are **averaged down** (box filter, 2×2 or 4×4 pixels per output pixel) as they are read; slots are created at the ceiling. For 8-bit files: averaged in colour, then encoded (DXT1) or mapped back to the palette | a 4096 pack plays at 1024² or 2048² with memory under control; averaging is better than the pack's own smaller edition would be. **Built 2026-12-03** (9.14), default **2048** (user: the format stays, only larger files) |
| **L3. Compressed by default above 1024²** | at a ceiling of 2048² or more, slots are DXT1 regardless of `Compress` (uncompressed 2048² fits only ~40 slots) | ~220 MB for all slots at 2048² |
| **L4. Offline conversion** | a tool (`tools/hdpack/`, OWN_TEXTURE_PACK_PLAN section 5.4 `hd_dxt\`) converts a pack once: averaged to the chosen size, compressed with the best (slow) encoder, written as `hd_dxt\<hash>.dds`-style files the loader hands straight to the surface | no compression or downscaling at load time (a pool hit costs the same as today), a quarter of the reading, ~2 MB per texture on disk at 2048² instead of 32 MB. **Partly done 2026-12-03 by the disk cache** (`[Textures] DiskCache`, 9.13): each file is compressed once in the game and kept; the tool remains for the slow, better encoder and for averaging down 4096² |
| **L5. 4 GB (optional)** | the large-address-aware bit ([`LARGE_ADDRESS_AWARE.md`](LARGE_ADDRESS_AWARE.md)): 4 GB on 64-bit Windows | the only way 4096² compressed (~870 MB) could fit; changes a game file, untested, opt-in |

Not planned: 4096² uncompressed (~7 GB), and 4096² at load time without L4 (minutes of stalls).

### 9.6 Compression quality: what DXT1 loses

DXT1 stores each 4×4 pixel block in 8 bytes: two RGB565 endpoint colours and a 2-bit index per pixel into four colours (the two endpoints and two in between), or three colours and "transparent".
- **Transparency is exact.** The game's alpha is on/off (A1R5G5B5, palette index 0); DXT1's 3-colour mode stores exactly that.
- **Colour precision is not the problem.** The endpoints are RGB565, at least as fine as the game's 15-bit colour (RGB555).
- **The loss is the four-colours-per-block limit.** A block with more than four distinct colours, or colours not on one line in colour space (sharp edges between three hues, fine text-like detail, dithering), gets some pixels approximated. Blocks with transparent pixels have only three colours.
- Measured (section 6b, the HD main-menu tile): mean channel difference **1.9 of 255**, below one step of the game's own 5-bit channels (8.2 of 255). Invisible at normal size; it shows, if anywhere, in flat 2D art with hard edges (menus, HUD, item pictures), not in the filtered, moving world.

**Our encoder is deliberately simple** (`dx_block` in `src/texture_dxt.inc`): the endpoints are the two opaque pixels farthest apart, then each pixel takes the nearest of the block's colours. No refinement of the endpoints, and 4-colour mode is used whenever the block has no transparent pixel (3-colour mode, which can be better for some blocks, is never tried for opaque ones). Good encoders do better with no change to the format or the memory.

### 9.7 Formats the game can use

The renderer is Direct3D 7; DXWrapper turns it into Direct3D 9. The device's format list includes DXT1-DXT5 (RENDERER_API).

| Format | Bytes per pixel | Quality against the source | Usable? |
|---|---|---|---|
| A1R5G5B5 uncompressed (`Compress=0`) | 2 | **lossless** (it is the source format) | yes: today's default |
| DXT1 / BC1 (`Compress=1`) | 0.5 | lossy: four colours per block | yes |
| DXT3 / DXT5 (BC2/BC3) | 1 | **the same colour block as DXT1**, plus 4-bit / interpolated alpha | yes, but no gain: the extra bytes only help soft transparency, which the game does not have |
| BC7 | 1 | near-lossless (up to 8 colours per block in several modes, chosen per block) | **no**: Direct3D 11 and later only; neither Direct3D 7 nor DXWrapper's Direct3D 9 has it |
| 8-bit palette (P8) | 1 | lossless for `hd\` files | **no in practice**: modern Direct3D 9 drivers do not offer P8 textures |
| A8R8G8B8 (phase 3) | 4 | lossless, full colour, soft alpha | yes, at twice today's uncompressed memory |

So there is **no compressed format that gets close to lossless** here. The choices are lossless at 2 bytes per pixel, or DXT1 at 0.5 with a better or worse encoder.

### 9.8 Plan for quality

| Step | What | Result |
|---|---|---|
| **Q1. Measure** | a tool (`tools/dxt_quality.py` or a C test in `tests/textures/`, reading the pack through `SBM_GAME_DIR` / a path, never committing pixels) runs `dx_block` over every file of the user's copy of the Nexus pack and reports per texture: PSNR, mean and worst-block error, share of blocks with more than four colours; the worst 20 listed with their class (interface / world) | where DXT1 hurts, in numbers; decides whether Q2-Q4 are worth it |
| **Q2. A better encoder** | endpoint refinement by least squares over the block's pixels (iterated with the index choice), and both modes tried for every block, keeping the better; candidates to port or compare against: stb_dxt (public domain), rgbcx from bc7enc_rdo (MIT / public domain). Same format, same memory; checked by Q1 and the existing decode tests | lower error everywhere, most in edges and gradients. Fast enough for load time if kept to one or two iterations; the slow, best variant goes into L4 |
| **Q3. Lossless where it shows** | `[Textures] Compress` gains a middle value: interface textures uncompressed, world textures DXT1 (the interface list, `textures_interface.txt`, already decides the class). Needs one more measurement: how many slots hold interface textures (a `TextureLog` session counts them) | menus, HUD and item pictures exact; the world compressed; memory between today's two settings |
| **Q4. Quality gate** | after compressing a texture, its worst-block error is checked; above a threshold the slot gets the uncompressed texture while the budget allows (a per-slot choice made at the first upload; slots are created before, so this needs uncompressed-capable slots, i.e. it only works together with Q3's middle setting or the budget counted for both) | the few textures DXT1 handles badly stay exact |

Order: Q1 first (an afternoon, no game change), then Q2 (offline tests decide), then Q3; Q4 only if Q1 shows a long tail of bad textures that Q3 does not cover.

### 9.9 HD textures on the graphics card only (idea, 2026-12-02)

**Where the memory goes today.** For each slot the renderer keeps two copies (RENDERER_API "Textures"; DEVLOG 2026-11-22):
1. the **slot surface** in system memory, inside the game's 2 GB (caps `00401808`: system memory). `OverWriteTexture` writes the game's pixels into it;
2. a **video-memory cache texture** (`[obj + 0x1F54 + 4*i] + 0x3C`, bound with `SetTexture`), refreshed from the surface after each upload by `IDirect3DDevice7::Load` (`0x1000E7F0`, called at `0x1000F63D` when record `+0x60` ≥ 0). This is what is drawn.

Today an HD slot enlarges **both**. Two measured facts point at a better split:
- **Memory is set by the slots, not by the pack.** ~109 slots are reused as areas change; a pack of 3,000 or 30,000 textures costs the same memory. Only the size of each slot counts.
- **A DXT1 slot's video copy cost nothing in the 2 GB** (+0 KB at its first upload, DEVLOG 2026-12-01 "DXT1 test result"), while an A1R5G5B5 slot's cost +2 MB. So a texture in video memory *can* live outside the process; whether it does depends on the format, the driver and the wrapper.

**The idea.** Keep each slot surface at the game's own 256² (128 KB, as the game made it) and make **only the video-memory texture** large, filled by us from the HD file:
- at creation: the slot is created at its original size (no enlarged descriptor); the HD slot's cache texture is created at 4×, 8× or 16× (DXT1 or A1R5G5B5), video memory only;
- at upload: the game's pixels go into the small surface as in the original game (the hash is taken from them, as now); then, instead of the renderer's refresh (`Load` from the small surface, which no longer matches the size), we write the HD file into **one shared staging surface** of the large size and `Load` it into the slot's cache texture. Without an HD file: the original enlarged, as now, through the same staging surface;
- the game draws with fractional texture coordinates, so a larger cache texture is drawn over the same area (as with the enlarged slots today).

**What it would save.** Per HD slot in the 2 GB: the 128 KB slot surface the game has anyway, plus nothing (if the wrapper keeps no copy). The one staging surface is fixed (2 MB at 1024² A1R5G5B5, 32 MB at 4096²; 0.5 / 8 MB in DXT1). The limit moves from the 2 GB to the graphics card's memory:

| Size | In the 2 GB today (109 slots) | In the 2 GB with this | On the graphics card, A1R5G5B5 | On the graphics card, DXT1 |
|---|---|---|---|---|
| 1024² | ~436 MB (~55 MB DXT1) | ~14 MB + staging | ~220 MB | ~55 MB |
| 2048² | does not fit uncompressed | ~14 MB + staging | ~870 MB | ~220 MB |
| 4096² | does not fit | ~14 MB + staging | ~3.5 GB | ~870 MB |

**Risks and what is not known.**
1. **The wrapper keeps a copy in the process (read in DXWrapper's source, 9.11).** Under plain Direct3D 9, DXWrapper creates every texture, system- or video-memory, in `D3DPOOL_MANAGED`, whose system-memory copy lives in the process. As bundled, this idea saves little; with `D3d9to9Ex=1` textures become `D3DPOOL_DEFAULT` + `D3DUSAGE_DYNAMIC` with no runtime copy, which may give the saving for all slots without any code (G0a). **Measured: it does not** (9.11, G0a result): 9Ex cost ~320 MB more.
2. **The renderer's refresh must be replaced for HD slots.** The cache index is assigned at `EndTextureCreation`; the cache texture is created by the renderer from the slot record's size. Either the record says 4× while the surface stays small (a record write, as option C in 4.3 needed), or the cache texture is replaced by one of ours (the pointer at entry `+0x3C`). Both are writes into the original renderer's data, checked before and after like our other patches.
3. **Lost surfaces.** On alt-tab or a mode change a video-memory texture can be lost. The renderer restores its cache from the slot surface, which would bring back the *small* picture. We keep the hash of each HD slot's current picture and write the HD file again after a restore (the file pool or a fresh read).
4. **The renderer's own uses of the slot size** (anything that reads the record's size while drawing) must not change; to check in the code (RENDERER_API).

**Experiment first (G0a, then G0), as the DXT1 test was:** G0a is an ini change only (9.11): `D3d9to9Ex=1` in `dxwrapper.ini`, the same play stretch with HD textures and `[Debug] TextureLog=1`, `memory:` lines compared with `D3d9to9Ex=0`. G0: `[Debug] TextureVramTest=1`: create one 2048² texture of our own in video memory only (A1R5G5B5 and DXT1), fill it through a staging surface, draw it for 20 seconds, and log the committed memory of the process before and after creation, after the first `Load`, and after an alt-tab. Run under DXWrapper on the desktop **and on an integrated-graphics laptop** (9.10). If the process cost is close to zero, build G1-G3; if the wrapper keeps a copy, this idea is dropped and 9.5 stands.

| Step | What | Result |
|---|---|---|
| **G0a. D3d9to9Ex** | the same session with `D3d9to9Ex` 0 and 1 (9.11): committed memory, free space, upload times, frame rate, alt-tab, a play test for flicker or crashes | whether DXWrapper's 9Ex mode takes the texture copies out of the 2 GB without code. **Done 2026-12-02 (desktop): no, ~320 MB less free; stays off** |
| **G0. Measure** | `TextureVramTest`, above | the process cost of a video-memory-only texture under DXWrapper, discrete and integrated |
| **G1. Small slot, large cache texture** | slots created at original size; HD slots get a large cache texture; our refresh through one staging surface | HD textures without the 2 GB cost; checked against the measured memory |
| **G2. Restore** | after a lost-surface restore, every HD slot's picture written again from its hash | alt-tab and mode changes keep HD textures |
| **G3. Budget by video memory** | the budget counts the graphics card's memory (`IDirectDraw7::GetAvailableVidMem`) instead of the process's free space for HD slots; the process reserve stays for the staging surface and pool | larger sizes where the card has room, smaller where it does not (9.10) |

### 9.10 Integrated graphics and lower-end PCs (user, 2026-12-02)

The user wants HD textures to work well on lower-end hardware too, such as a laptop with **Intel integrated graphics**. What changes there:

| | Discrete card (e.g. the user's desktop) | Integrated graphics (Intel Iris Xe / UHD, AMD APUs) |
|---|---|---|
| Graphics memory | its own (8-16 GB) | **shared with the system's RAM**: Windows lends it part of the RAM (often up to half). Textures on the "graphics card" use the laptop's RAM, but **outside the game's 2 GB** |
| Memory bandwidth | high (hundreds of GB/s) | **low** (shared, tens of GB/s): sampling large uncompressed textures costs frame rate |
| CPU | desktop | laptop, often slower: compression at load time takes longer |
| Disk | often fast | usually an SSD; fine |
| Screen | 4K | often 1080p or 1440p |

What follows for the design:
1. **Compression matters more, not less.** DXT1 is a quarter of the memory and a quarter of the bandwidth of A1R5G5B5. On integrated graphics it should be the default.
2. **The useful size is smaller.** At 1080p a 256 menu tile covers ~510 screen pixels (4:3 area 1440 × 1080, 2.25× the game's 640 × 480): **1024² is already 2 texture pixels per screen pixel.** 2048² or 4096² gives nothing visible there and costs memory, bandwidth and loading time. A ceiling of 1024² (or even 512²) fits.
3. **Offline conversion (L4) helps most here**: no compression on a slower CPU at load time, a quarter of the disk reading.
4. **9.9 still helps.** Moving the HD textures out of the 2 GB is about the game's address space, which is the same on every PC; on integrated graphics the textures then use shared RAM, of which a laptop with 16 GB has plenty for ~55-220 MB.
5. **Laptops with two GPUs** (Intel plus NVIDIA/AMD): Windows may run the game on the integrated one. Windows' graphics settings (Settings → Display → Graphics → the game's exe → High performance) pick the discrete one; DXWrapper's `GraphicsHybridAdapter` is the other route. The README should say so.

**An automatic profile** (step P1): `[Textures] Quality = Auto` (default) / `Low` / `Medium` / `High`, where Auto chooses from what the device reports at start-up:

| Profile | When Auto picks it | Size ceiling | Format | Cache |
|---|---|---|---|---|
| Low | integrated graphics (adapter vendor Intel `0x8086`, or video memory reported below ~2 GB), or a screen narrower than 1920 | 1024² (512² if memory is short) | DXT1 | 16 MB |
| Medium | a discrete card, screen up to 2560 wide | 1024² | DXT1 (interface uncompressed when Q3 exists) | 32 MB |
| High | a discrete card with ≥ 6 GB, screen 2560 or wider | 2048² (with 9.9 or L4) | DXT1 (interface uncompressed when Q3 exists) | 64 MB |

Sources for Auto: `IDirectDraw7::GetDeviceIdentifier` (vendor and device ids, driver name), `IDirectDraw7::GetAvailableVidMem` (total and free video memory: on integrated graphics this reports the shared amount), and the game's screen size. Every choice is written to the log (`hd textures: profile Low (Intel, 128 MB reported, 1920x1080)`), and each value can be overridden in the ini (`MaxSize`, `Compress`, `CacheMB` win over the profile).

**What a player can do today, no code** (user, 2026-12-02; the text for P2):
- Plug the laptop in and set Windows' power mode to *Best performance*; Intel Graphics Command Center has its own power setting (maximum performance). Integrated graphics slows down a lot on battery or a balanced plan.
- Pick a lower resolution in the game's launcher if the frame rate is low: 1080p is about a quarter of the pixels of 4K, and every feature of the mod follows the screen size.
- Keep `EnableVSync` and `LimitPerFrameFPS=60` on in `dxwrapper.ini` (bundled): on a laptop they also keep the chip cool, so it does not slow itself down.
- Leave `AnisotropicFiltering` and `AntiAliasing` off in `dxwrapper.ini` (bundled off): both cost the memory bandwidth integrated graphics is short of.
- HD textures: `[Textures] Compress=1` (a quarter of the memory and bandwidth), or HD for the interface only (`World=0`), and a lower `CacheMB` when memory is tight.
- `ShowFPSCounter=1` in `dxwrapper.ini` shows the frame rate, for comparing settings.
- Two GPUs: Settings → Display → Graphics → the game's exe → High performance (or DXWrapper's `GraphicsHybridAdapter`).
- `SingleProcAffinity=1` runs the game on CPU 0. On Intel CPUs with performance and efficiency cores, CPU 0 is a performance core, so it is the right one; worth confirming on the laptop (Task Manager).

**What the mod can do for integrated graphics, besides the profiles:**
1. **Read ahead on a background thread** (P3). On a slower laptop CPU and disk, area changes are where stutter shows: each new texture is read, converted and uploaded on the game's thread. A reader thread could fill the file pool before the game asks: the files of the textures seen last time in this area (a small per-area list kept beside the pool, by the hashes in the order they came), or the next files in the pack's index. Only file reading moves off the game's thread; conversion and uploads stay where they are (all Direct3D calls on the main thread, CLAUDE.md code rules). With offline conversion (L4) the read file is ready to upload as is.
2. **Match texture size to what is drawn** (P4). The slots have one mip level: an HD world texture drawn small on screen still samples its full size, which costs bandwidth (cache misses) and shimmers. Matching the HD size to the screen (the 9.10 profiles, `MaxSize`) does most of it. Real mip levels would need the slot created with a mip chain (the renderer's create call, flags in the slot record, and `Load` per level), a larger change to the renderer's textures; DXWrapper's `DdrawForceMipMapAutoGen` only applies to surfaces the game already creates as mipmaps. To decide after P0 shows whether bandwidth is the limit.
3. **Measure our own cost** (P5). Our hooks run on every draw call (`hook_pre`/`hook_post`, the UI re-layout, the text hook, the texture hooks). On a laptop CPU with logging off, time a frame with the mod against `[Debug] Stock=1` (QueryPerformanceCounter around the hooks, totals every 10 s in the log, as `upload time:` does) and trim what costs most.
4. **`D3d9to9Ex`** (G0a, 9.11) also switches DXWrapper's swap effect to `D3DSWAPEFFECT_FLIPEX` (read in its source): less overhead and latency in borderless fullscreen (`FullscreenWindowMode`), which may help integrated graphics more than discrete cards. Its memory behaviour on Intel drivers (dynamic textures in shared memory, possibly mapped into the process) is the part to measure there.

**What to avoid on integrated graphics:** DXVK (Vulkan driver support for Intel integrated graphics on Windows is uncertain; only if G0a fails, and tested on the laptop first); 4096² textures (nothing more shows at laptop resolutions, and they cost memory, bandwidth and loading time).

**Testing on integrated graphics** (the user's laptop): every measuring step (G0, the 9.4 memory session, Q1's numbers are hardware-independent) is run there too: committed memory per HD slot, video memory reported, frame rate with and without HD textures (uncompressed vs DXT1), loading time of an area change, and that DXWrapper's settings (`SingleProcAffinity`, v-sync, the 60 FPS cap) behave the same.

| Step | What | Result |
|---|---|---|
| **P0. Laptop baseline** | the 9.4 session on the Intel laptop: no HD, HD uncompressed, HD DXT1; frame rate, loading time, memory | what integrated graphics costs today |
| **P1. Profiles** | `[Textures] Quality` with Auto, the device read at start-up, the log line, ini overrides | sensible defaults on every PC without the player choosing |
| **P2. README** | a short "Laptops and integrated graphics" note from the player list above: power mode, resolution, the profile, the high-performance GPU setting | players on laptops know the settings that matter |
| **P3. Read ahead** | a background thread fills the file pool with the textures expected next (per-area list, or the pack index); conversion and uploads stay on the game's thread | shorter stutter at area changes; measured as `upload time:` and area-change loading time on the laptop |
| **P4. Size to the screen, maybe mip levels** | after P0: if bandwidth limits, smaller HD sizes by profile first; mip levels for HD world slots only if that is not enough | fewer cache misses and less shimmer on distant surfaces |
| **P5. Our own cost** | frame-time share of our hooks on the laptop, logged every 10 s, against `Stock=1` | the mod costs no visible frame rate on a weak CPU |

### 9.11 What DXWrapper offers (review, 2026-12-02)

The user asked whether DXWrapper's features (it can load extra DLLs into the game) help with the memory problem, and had an answer from another AI checked. Read: DXWrapper's README, all 25 wiki pages, `Settings/AllSettings.ini`, and the source of its DirectDraw 7 → Direct3D 9 conversion (`ddraw/IDirectDrawSurfaceX.cpp` and `.h`, `ddraw/IDirectDrawX.cpp`, `d3d9/d3d9.cpp`, `d3d9/IDirect3D9Ex.cpp`, `d3d9/IDirect3DDevice9Ex.cpp`, `Settings/Settings.h`; master branch, 2026-12-02; parts of the long files only as summaries, marked below).

**Where DXWrapper puts a texture (`Dd7to9`, as bundled).** `CreateD9Surface` picks the pool: a surface with `DDSCAPS_TEXTURE` gets **`D3DPOOL_MANAGED`**, whether the game asked for system or video memory; `D3DPOOL_DEFAULT` only for render targets and depth buffers (the pool statement read as a summary; `IsSurfaceTexture`/`IsSurfaceManaged` read verbatim in the header). Direct3D 9 keeps a system-memory copy of every managed texture **inside the process**. So under DXWrapper the game's slot surface and its video cache texture are probably both managed, each with a copy in the 2 GB. Also: on a device reset (alt-tab) `ReleaseD9Surface` copies every texture into `LostDeviceBackup` before releasing it (verbatim), a temporary third copy; DXT FourCC textures are supported and never emulated (no extra DXWrapper copy). Our earlier numbers (+0 KB for the DXT1 video copy, ~4 MB per 1024² slot) were measured under DDrawCompat and may not hold under DXWrapper: the 9.4 session matters more.

**`D3d9to9Ex = 1`: the one setting that may help.** The other AI's main point, confirmed in the code: `Dd7to9` creates its Direct3D 9 object through `d9_Direct3DCreate9`, which with `D3d9to9Ex` makes a Direct3D 9Ex object, and its `CreateDevice` creates an Ex device when `IsForcingD3d9to9Ex()` (not read). The Ex device's `CreateTexture` rewrites `D3DPOOL_MANAGED` to **`D3DPOOL_DEFAULT` + `D3DUSAGE_DYNAMIC`** (verbatim), with no copy kept by DXWrapper; Ex devices also do not lose `DEFAULT` resources on alt-tab. If it works, the texture copies leave the 2 GB for every slot, HD or not, with no code of ours. Open:
1. whether `IsForcingD3d9to9Ex()` is true for `Dd7to9` (the condition was not read);
2. a dynamic texture must be lockable; the driver may keep it in memory it maps into the process (likely on integrated graphics, where all "video" memory is shared), which would bring part of the cost back;
3. the game uploads by `IDirect3DDevice7::Load` (DXWrapper: `Blt` → `UpdateSurface`, or lock and copy); between two dynamic textures this takes the slower path: upload time and frame rate to check;
4. stability under the game: flicker, crashes, alt-tab (a normal play test, as for `SingleProcAffinity`).
Step **G0a** in 9.9 measures it.

**G0a result, desktop (RTX 5080, 2026-12-02, `Compress=1`, same save): 9Ex is worse.** DXWrapper did create a 9Ex device (`IID_IDirect3DDevice9Ex`), but in play the process had **~684 MB free instead of ~1,005 MB** (private memory ~957 MB instead of ~573; largest free block 491 MB instead of 813). The difference appears with the first uploads (821 vs 1,010 MB free after 122), so the driver keeps the dynamic textures in memory mapped into the process, more than the managed copies cost. Our surface writes were also slower (151 ms vs 24 ms for the first 122 uploads). **`D3d9to9Ex` stays 0**; G0a with uncompressed textures is not needed. Sessions 26400 (9Ex off) and 17544 (on).

**HD cost under DXWrapper (run 3, session 12436, 9Ex off, `Compress=0`, 2026-12-02):** uncompressed 4× HD textures left **~838 MB free in play** (lowest 806, largest block 649 MB) against ~1,005 MB with DXT1: ~170 MB more for 109 slots, less than the ~380 MB the DDrawCompat-era numbers predicted (9.2). Uploads, though, took **~45 ms each** (789 in 35.8 s, almost all in the renderer's own conversion and `Load`), against ~3 ms each with DXT1 (1,748 in 5.6 s), where our writes replace the renderer's: **area changes paused ~3-4.5 s** instead of ~0.7 s. On a slower laptop CPU this is the bigger problem than memory: DXT1 is the faster path as well as the smaller one. Our own texture swaps (`th_*`) run before the wrapper and are unaffected.

**Note (2026-12-16, DEVLOG "[Textures] FullColor"):** the game asks the renderer to make the copy it draws from in DXT1 for every texture whose description has flag `0x40`, which HD slots keep. So `Compress=0` was probably never uncompressed on screen, and much of its ~45 ms per upload was probably that compression (not measured with a pack). With `FullColor=1` the flag is gone: to be measured with `Compress=0` before using the figures above, expecting more memory and faster uploads.

**What else the documentation and code offer:**

| Feature | Helps? | Why |
|---|---|---|
| `LoadCustomDllPath`, `LoadPlugins` (ASI loader) | no | a loaded DLL lives in the same 32-bit process and its 2 GB; our DLL already loads early as the renderer proxy |
| Large address aware (4 GB) | not offered | the exe's header flag is read when Windows starts the process; no DLL can change it. Notes in `LARGE_ADDRESS_AWARE.md` (would change the game's exe; not planned) |
| `DdrawEmulateSurface`, `DdrawEmulateLock`, `DdrawExtraEmulationSize`, `DdrawKeepAllInterfaceCache` | no | each **adds** system-memory copies |
| `DdrawLimitFreeMemory` | no | limits the video memory *reported* to games that misread it |
| `GetAvailableVidMem` | partly | DXWrapper marks it "Partial": total from its adapter cache, free from `GetAvailableTextureMem`. Good enough to tell integrated from discrete for the 9.10 profiles, not as an exact budget |
| `AnisotropicFiltering` | a little, for the world | the wiki says little effect, but the Ex device wrapper does set `D3DSAMP_MAXANISOTROPY` and anisotropic filters. Only world surfaces seen at an angle gain; menus and the HUD do not; costs frame rate on integrated graphics. A later option, not a default |
| `DdrawLimitTextureFormats` | no | for games that crash on long format lists; Soulbringer does not |
| Texture replacement, dumping, size limits, DXT conversion | not offered | nothing in the documentation, settings or the code read |
| `GraphicsHybridAdapter` | for two-GPU laptops | asks for the second adapter; listed in 9.10 |
| DXVK under `Dd7to9` (wiki "How to enable DXVK") | maybe | DXVK's `d3d9.textureMemory` (default 100 MB) caps the virtual memory used for locked textures in 32-bit games. DXVK's driver documentation is about Linux; on Windows it needs a recent Vulkan driver, and Intel integrated graphics are untested here. Only if G0a fails |

**Claims from the other AI that do not apply:** "DXWrapper removes a 2048² hardware cap": the game never checks our HD textures; our loader reads them, and a 4096² file is rejected only by our exact-size check (9.1). "The game's file loader must recognise the format": the game never sees the HD files. "The game reads the 4K files into its own heap, so a 4 GB patch is needed": our loader reads through a fixed buffer and the `CacheMB` pool (a 4096² file needs a 32 MB staging buffer, 9.5), and the 4 GB patch changes the exe.

**If G0a fails:** our own Direct3D 9 textures (step **G4**, an idea): underneath DXWrapper everything is Direct3D 9; with the Direct3D 9 device in hand (e.g. its creation seen through `d3d9.dll`), HD slots could be `D3DPOOL_DEFAULT` textures of our own, bound in place of the slot's at draw time. No copy in the process, but it depends on DXWrapper's inner workings (state caching, its own `SetTexture`), breaks with its updates, and needs restoring after a device reset. Only after G0a and G0.

### 9.13 Disk cache and a larger pool (built 2026-12-03)

The DXWrapper runs (9.11) showed where HD loading time goes with `Compress=1`: of 5.6 s spent on 1,748 uploads, **4.8 s was compressing** HD files, 0.5 s reading them and 0.2 s writing; and 449 files were read for 303 different textures (146 read and compressed again after leaving the 64 MB pool). The user chose two fixes:

1. **Disk cache** (`[Textures] DiskCache=1`, default; only with `Compress=1`): when an HD file is compressed, the result is also written to `SoulbringerModern\texture_cache\<hash>.dxt`: a 64-byte header (`ThDcHead`: magic, encoder version `TH_DC_VERSION`, size, source format, texture hash, the pack file's size and last-write time, the FNV-1a 64 of the palette for 8-bit sources) and the 512 KB of blocks. On a pool miss the loader reads the cache file if its header is exactly what it would write now, and only otherwise reads and compresses the pack file (and rewrites the cache file). So a changed or replaced pack, another palette or a new encoder (raise `TH_DC_VERSION` when `dx_block`'s output changes) are recompressed by themselves. A short or broken file fails the size check and is rewritten; after three write failures (disk full, no rights) writing stops for the session. Enlarged originals (no HD file) are not cached: they are cheap. Disk: ~0.5 MB per texture, ~1.6 GB for all ~3,200 files of the current pack.
2. **`CacheMB` 64 → 128** by default (**reverted to 64 the same day**, user: with the disk cache a texture that leaves the pool is read back in ~1 ms instead of compressed again, so the larger pool no longer pays for its 64 MB; see the result below): 256 compressed textures (or 64 uncompressed) in memory; with ~1,000 MB free in play this costs nothing that matters.

Expected: the first visit to an area as before (~0.7 s at an area change); later visits, in this session or the next, read 512 KB per texture instead of 1-2 MB and skip the compression: about a tenth of the time. Log: `hd textures: disk cache <folder>` at start-up, and the summary line counts `from the pool`, `from the disk cache`, `read and compressed` and `disk cache: N written`; reading the cache counts as `HD file read` in the `upload time:` lines. Stock: `DiskCache` only matters while HD textures are on (replay `stock_test` FOLLOW). Offline test: the header (`tests/textures`). To check in game: two sessions on the same route; the second should show nearly all HD textures `from the disk cache` and much smaller `upload time:` bursts.

**Result (2026-12-03, desktop, sessions 15884 and 9512, same route, the cache emptied first):**

| | Session A (cache empty) | Session B (cache filled) |
|---|---|---|
| HD textures | 389: 143 from the pool, 246 read and compressed | 615: 364 from the pool, **246 from the disk cache**, 5 read and compressed |
| written to the cache | 246 files | 5 |
| all uploads | 434 in 2,899 ms (2,643 ms compressing) | 679 in **254 ms** |
| first area | 188 uploads in 1,402 ms | 122 uploads in **52 ms** |
| later area changes | 370-510 ms | **10-80 ms** |
| free in play | ~940 MB | ~942 MB |

Cache folder: 251 files of 524,352 bytes (64-byte header + 512 KB), 127 MB. The pause at an area change went from about half a second to a few hundredths. Free memory is ~65 MB below run 1 (~1,005 MB): the pool's extra 64 MB, as expected; `CacheMB` went back to 64 after this test. Session B read cache files the OS had just written (in its file cache); after a reboot the first reads come from the disk, still a quarter of the pack file's size and no compression.

### 9.14 Packs up to 4096² (L1 + L2, built 2026-12-03)

The user heard that the Nexus pack's update keeps its format (the same folders, names and raw 8-bit/16-bit files) and only grows to 4096 × 4096, and asked for support before it is out.

- **Index** (`texture_log.inc`): `tl_pack_folder` accepts files of 1024², 2048² or 4096² pixels (`tl_pack_side_of`: from the size and the folder's bytes per pixel); each entry keeps its side (`g_tlPackSide`, `tl_pack_side`), and the largest side and file are kept (`g_tlPackMaxSide`, `g_tlPackMaxBytes`). Log: `textures: HD pack in ...: hd\ N, hd_b16\ M files, largest S x S`.
- **Slot size** (`th_slot_scale`): 4× as before unless the pack has larger files; then 8× or 16×, but never above `[Textures] MaxSize` (1024/2048/4096, default **2048**: as sharp as a 4K screen shows, 9.3). Decided once at start-up from the index, so a pack of 1024 files behaves exactly as before. Log: `hd textures: pack files up to S x S, MaxSize M: slots enlarged Kx (...)`.
- **Resampling at load** (each file's own scale from `tl_pack_side`, `th_file_scale`): a file of the slot's size as before; a **larger** file averaged down (each output pixel the average of r × r file pixels; transparent if more than half are, otherwise the average of the opaque ones, so no dark fringes; 8-bit files averaged through the palette): `dx_from_scaled` (compressed, `texture_dxt.inc`) or `th_resample_raw` (uncompressed: 16-bit averaged, 8-bit the middle pixel, since indices cannot be averaged); a **smaller** file (a mixed pack) enlarged by nearest sampling. Compressed results go into the disk cache as before (the header's size and source size tell a 4096 source from a 1024 one).
- **Buffers**: the read buffer is the larger of the largest file and a slot's raw size, the pool blocks and the compressed-original buffer follow the slot size; all allocated at start-up only when larger than today's 2 MB / 512 KB (a 4096 16-bit pack at MaxSize 2048: 32 MB read buffer, 2 MB pool blocks, 2 MB temporary). Budget per slot: twice the pool block (1 MB at 4× DXT1, 4 MB at 8×).
- **Unchanged with today's pack**: 4× slots, the same buffers, budget and cache files (the existing `texture_cache` stays valid).
- **Not done**: L3 (DXT1 forced above 1024²; with `Compress=0` a 2048 slot costs ~16 MB and the budget limits how many are enlarged), L4's slow encoder, MaxSize below 1024 (the enlarged originals' solid-block compression needs 4× or more).
- **Tests**: `tests/textures`: sides from sizes, per-folder sides, the slot scale and MaxSize rounding, file scales, uncompressed averaging (colour, the transparency majority, 8-bit middle pixel, nearest enlargement), compressed averaging through the palette. In game: a test pack made from the current one with some files enlarged to 2048 and 4096 (`tools/hd_test_pack.py`); see the DEVLOG for the session.
- **Result (2026-12-03, session 15376, MaxSize 2048):** works (8x slots, 0 file errors, clean unload); free in play ~580-610 MB against ~940-1,000 MB with the 1024 pack (~400 MB more: 2 MB slots, doubled by DXWrapper's managed copies, plus a 32 MB read buffer); first visit to an area 2-4.5 s while compressing, then ~0.8 ms per upload from the disk cache; disk cache 2 MB per texture (~6.4 GB for the whole pack). The user considers it working; no further test planned (MaxSize=1024 with a large pack untested).

### 9.15 Texture glitches: ours or DXWrapper's? (notes, 2026-12-03)

The user asked whether Soulbringer Modern can fix odd texture glitches or whether that is DXWrapper's job. It depends on the layer:

game -> **Soulbringer Modern** (`D3d7Lib.dll`) -> the original renderer -> DirectDraw / Direct3D 7 -> **DXWrapper** (`Dd7to9`, Direct3D 9) -> the graphics driver

**What Soulbringer Modern can fix** (it sees every renderer call and has the Direct3D 7 device, orig+0x21FC8):
- **the pictures:** colours, palette, transparent edges (dark or bright fringes), a texture loaded at the wrong size; we already replace them (HD textures);
- **texture coordinates:** stretched or offset textures, half-pixel seams between tiles; the vertex hook that re-places the HUD can change UVs too;
- **sampling, per draw:** filtering (blur, blockiness), addressing (wrap vs clamp: lines at tile edges), mipmap LOD bias (shimmer in the distance), alpha test (ragged or haloed cut-outs such as foliage), through `SetRenderState` / `SetTextureStageState`;
- **anything our own features cause** (HD textures, DXT1, enlarged slots, font pages).

**What DXWrapper or the driver handles:** the Direct3D 7 -> 9 conversion (colour keys, palettes, surface locks, gamma, lost surfaces after alt-tab), anisotropic filtering, anti-aliasing, v-sync and frame pacing (its settings; some could be forced per draw by us if needed), and driver bugs.

**Telling them apart** (one layer off at a time):
1. `[Debug] Stock=1`: the glitch stays -> not one of our changes.
2. `[Textures] World=0` / `Interface=0`, `Compress=0`: it goes -> our texture loader.
3. Without DXWrapper's `ddraw.dll` for one test: it goes -> DXWrapper's conversion.
4. For a glitch on screen: F11 with `FrameCapture=1`; the paired capture lists every draw of that frame with its texture, position and UVs.

Nothing built; a fix is chosen per glitch once one is reported (record it in `KNOWN_CRASHES.md` if it is a crash, else DEVLOG).

### 9.12 Decisions for the user

1. ~~Ceiling for larger packs~~: **done 2026-12-03: `MaxSize` default 2048** (user: build it now; tested with a 2048/4096 test pack, 9.14).
2. Offline conversion (L4) as the way to ship big packs, instead of compressing at load time?
3. Large-address-aware (L5): stays notes only, or opt-in once tested?
4. Quality: start with the measurement (Q1)?
5. Graphics-card-only textures: run the experiment (G0), on the desktop and the laptop?
6. Profiles (P1): `Quality=Auto` as the default, with DXT1 on integrated graphics?
7. ~~`D3d9to9Ex` (G0a)~~: measured 2026-12-02, worse (~320 MB less free); stays off.
8. ~~`Compress=1` as the default~~: **done 2026-12-03 (user: default on).** run 3 showed uncompressed uploads take ~45 ms each (area changes ~3-4.5 s) against ~3 ms with DXT1, and ~170 MB more memory. Make DXT1 the default once the quality check (Q1) is done, or now?

**Suggested order:** G0a (an ini change, 9.11), G0 and the 9.4 session (desktop and laptop: they decide between 9.9 and the 2 GB budget of 9.5), Q1 (offline), then L1 + L2 (any pack size, a ceiling), P1 (profiles), Q2, then G1-G3 or L4 depending on G0.
