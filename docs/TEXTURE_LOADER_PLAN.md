# Texture loader plan: HD textures in the game (ROADMAP 0.4)

Written 2026-12-01. Status (updated 2026-12-01, branch `texture-work`): **phases 0 and 1 done and play-tested; most of phase 2 built; compressed HD textures (DXT1) built as an experimental option (`[Textures] Compress`); phases 3-5 open.** Results: sections 6a and 6b. Original status: plan only. Goal: load replacement textures larger than the game's own, starting with what is already proven to work by an existing mod on Nexus Mods, and fixing that mod's shortcomings. The 4 GB address-space idea that came up along the way is written up separately and is **not** part of this plan: [`LARGE_ADDRESS_AWARE.md`](LARGE_ADDRESS_AWARE.md).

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

**Where the pack goes** (user, 2026-12-01, after phase 1): by default `HDTextures\` in the game folder, shipped in the zip with a README, holding the pack in its own layout (`HDTextures\hd\`, `HDTextures\hd_b16\`, unchanged for compatibility); `[Debug] TexturePackDir` overrides.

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

**Rule 2: a budget checked before anything is enlarged.** At the first `CreateTexture` the proxy walks the address space (`VirtualQuery`) and notes the total free space and the largest free block. It then enlarges slots one by one, counting each surface (2 MB at 1024² 16-bit, 4 MB at 32-bit), plus the file pool, and stops when the estimated free space after the game's own needs would fall below a **reserve** (`[Debug] TextureReserveMB`, default 768 MB to start with, tuned in phase 0 from the measured peak of a normal session). Slots not enlarged keep working at their original size; the log says `textures: limited by memory, N of M slots enlarged`. The order: interface slots first (the slot map, option B), then the rest.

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
| Bigger than 4× (2048²): the renderer's size routine (`0x1000F800`) clamps ≥ 512 to 256 when flag `0x80` is set; above 1024 untested | not in this plan. A pack at 4× is what exists; larger sizes only after a test, per texture |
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
| **1. Parity with the Nexus mod**. **Done 2026-12-01** (sessions 19836 and 28236: 109 slots enlarged, HD menus, HUD and world, no file errors; section 6b): `src/texture_hd.inc`. Changed from the plan: uploads without an HD file are enlarged in software into one shared 2 MB buffer instead of option C (phase 0 showed the renderer does not enlarge square slots by itself, and the record write is untested); the reserve check of section 4.5 rule 2 is already in (`[Debug] TextureReserveMB`, default 384: the game used ~110 MB after its texture creation in both sessions); the file pool is fixed at start-up; `[Debug] TexturePackDir` for a pack outside the game folder | Option A (every candidate 4×), section 4.4 lookups with the index, file data passed directly, option C for uploads without HD, font slots and `0xF0` excluded, `[Textures] Interface` / `World` with the interface list (section 4.3a), `CacheMB` | In game: the same HD textures as with the Nexus mod (screenshots side by side at the jetty, Ellis's shack, a town, menus), HD fonts unchanged; `Interface=1 World=0` gives HD menus and HUD over the original world, `Interface=0 World=1` the other way round, both off = the original game; no crash over a long session; memory peak logged and below the Nexus mod's |
| **2. Memory**. **Mostly built 2026-12-01**: the fixed file pool, the reserve check, fail-soft paths, `memory:` lines, and (new, not in the plan) compression. **Dropped:** the slot map (option B): 106 of 108 slots used got an HD texture at some point, so it would save ~2 slots. **Open:** the soak test, the forced low-memory session, the plot in `tools/sbm_log.py` | Section 4.5 in full: fixed file pool with least-recently-used replacement, the reserve check before enlarging, the slot map (option B) as the default, fail-soft paths, `memory:` lines and a plot in `tools/sbm_log.py` | **Soak test:** a session of 2+ hours (several areas, menus, conversations, saves and loads, alt-tab), the free address space flat after the first visit to each area, no allocation by the proxy after start-up (counted in the log), no crash. Plus a forced low-memory session (`TextureReserveMB` set very high) showing the limited mode and the originals |
| **2b. Compressed HD textures (DXT1)** (not in the original plan). **Built 2026-12-01, experimental, off by default** (`[Textures] Compress=1`): HD slots created as DXT1, every upload compressed and written by us (`src/texture_dxt.inc`), the renderer's own upload skipped; the pool holds compressed textures (512 KB). Results: ~0.5 MB per slot instead of ~4 MB (free in play ~900 MB instead of ~513 MB), a new texture ~5-7 ms, a pool hit ~0.2 ms, no visible difference in the side-by-side test. **Next:** more play-testing (transparent edges, alt-tab, long sessions); optionally pre-compressed pack files (`hd_dxt\`, made by a tool) so nothing is compressed at load time | The user, after more testing, decides whether it becomes the default |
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
3. What maximum texture size does the D3D7 device report through DDrawCompat on the user's PC? 16384 x 16384, no power-of-two or square rule (section 6a).
4. How much of the game does the Nexus pack cover? Partly answered (section 2.4): menus, HUD, item pictures and many texture pages from `data\`; the other ~2,630 files are textures the game builds at load time (level data), so their coverage is known only from a session with the measuring build. Who made it: HelloKittyDeathMachine (section 2.0; credited and linked in the README).
5. Are there game textures larger than 256² or in other formats that a pack would want to replace (the start-up list measured only 256² code 1 and code 4)?
6. Is option C's write into the renderer's slot record safe across the renderer's own reloads (`DestroyAllTextures`, alt-tab with lost surfaces)?
7. Interface or world: the conversation portraits, the loading screens, the map's terrain pages (`ea*`), the journal's illustrations? Decided with the user when the list is made (phase 0); the rule in section 4.3a (drawn flat = interface) gives the first answer.
