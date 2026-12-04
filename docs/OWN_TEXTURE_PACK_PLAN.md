# Own texture pack plan: making our own HD pack

Written 2026-12-01. Status (updated 2026-12-01): **phase 2's capture tool is built** (`[Debug] TextureDump`, src/texture_log.inc: 414 textures dumped in the first sessions, every file checked against its name); the DXT1 encoder of the compressed HD textures (`src/texture_dxt.inc`, `dx_*`, plain C with tests) can make the pre-compressed files of section 5.4; everything else open. Original status: plan only. Companion to [`TEXTURE_LOADER_PLAN.md`](TEXTURE_LOADER_PLAN.md), which covers *loading* HD textures in the game. This plan covers *making* them: our own pack, built from the player's own copy of the game, so Soulbringer Modern doesn't depend on the Nexus Mods pack staying available (user, 2026-12-01: "just in case the original mod on Nexus Mods ever goes down or disappears").

---

## 1. Summary

- **Right away, no code:** keep a private backup of the Nexus pack as downloaded (the user has it: `soulbringer-github\soulbringer-nexus-texturemod`, 5.1 GB). That covers "it disappears" for the user's own play. It is never committed or redistributed (section 2).
- **Our own pack**, in four steps: **capture** every texture the game uploads (from the game's files where possible, at runtime for the rest), **upscale** them 4× with an AI upscaler, **convert** them into the pack formats, **review** them. All of it scripted and repeatable, with a manifest so the same pack can be rebuilt.
- **Same format as the Nexus pack** (`hd\`, `hd_b16\`, file name = FNV-1a 64 hash of the original upload), so Soulbringer Modern loads either pack, or both; plus the full-colour `hd_32\` folder of TEXTURE_LOADER_PLAN phase 3, which only our pack will have.
- **What gets published** (the tools, the manifest of hashes and names) contains no game art. The textures themselves are derived from the game's art, so whether and where a finished pack is shared is the user's decision (section 2).

---

## 2. Legal and distribution

- The Nexus Mods pack this plan backs up: "HD Textures" by HelloKittyDeathMachine, https://www.nexusmods.com/soulbringer/mods/2 .
- The game's textures are copyrighted art. An upscaled texture is derived from it. Like the Nexus pack, **an HD pack never goes into the repository or the release zip** (the same rule as for the game's fonts and data: CLAUDE.md "Testing on the user's PC", README "Legal").
- What the repository can hold: the **tools**, the **manifest** (hashes, game file names, sizes, classes, notes: facts about the files, no pixels), review lists, and test data made by hand.
- Ways a finished pack can reach players, for the user to decide later (not part of this plan):
  1. **Build it yourself**: a player runs the tools on their own game (needs a graphics card for the upscaler, about an hour). Nothing derived from the game is distributed at all. The safest route, and what the tools are designed for.
  2. **A pack hosted separately** (e.g. on Nexus Mods, as the existing one is): convenient for players; the same legal position as the existing pack. The user's call.
- The upscaler and its model each have a licence of their own (section 5.3); only ones whose licence allows the use are chosen, and neither is bundled.
- A private backup of the downloaded Nexus pack for the user's own play is fine; redistributing it is not (it has no licence: TEXTURE_LOADER_PLAN section 2.1).

---

## 3. What has to be captured

Measured 2026-12-01 (TEXTURE_LOADER_PLAN section 2.4):

| Source | How many | How to capture | In the Nexus pack |
|---|---|---|---|
| `data\*.b16` (256², 16-bit): menus, HUD, item pictures, sprite pages | 515 | read the file: its bytes are exactly what the game uploads (hash = pack name, checked) | 509 |
| `data\*.bin` (256², 8-bit): world and sprite pages, map | 568 (of which the 8-bit menu copies and unused placeholders are not used at high resolution) | read the file | 80 |
| Level textures (built by the game at load time, probably from the `.ty7` files in `levels\`) | ~2,600 or more (the Nexus pack has 2,631 that match no file) | **at runtime**: the dump of TEXTURE_LOADER_PLAN section 4.7, `[Debug] TextureDump=1` | 2,631 |
| Anything else the game uploads (generated or combined textures) | unknown | runtime dump | unknown |

**The runtime dump is the reference.** It writes exactly the bytes the game hands to `OverWriteTexture`, named by their hash, so whatever it captures is by definition what the loader will look up. The file reads are a shortcut for the `data\` textures (available without playing); the dump confirms them.

**Getting every texture means visiting every area.** The user's planned playthrough (ROADMAP 0.2 "On hold") is the natural moment: play it with `TextureDump=1` on. The dump writes each distinct texture once (64–128 KB each; ~3,500 textures ≈ 400 MB) and logs where it was first seen (area, screen), which also tells which part of the game each texture belongs to. Coverage can be checked against the Nexus pack: every Nexus hash we have not dumped yet is a texture still missing from our capture (we can count them, without using their art).

Not captured: the font pages (`0x4E`–`0x51`, Soulbringer Modern's HD fonts) and our own slot `0xF0`; slots uploaded several times a second (animations, video), which the loader excludes anyway (TEXTURE_LOADER_PLAN section 5).

Decoding the `.ty7` format would allow capturing level textures without playing. Not planned: the runtime dump gets the same result, and is exact by construction.

---

## 4. The manifest

One text file in the repository, `tools/hdpack/manifest.txt`, one line per texture:

```
# hash             format  size  class      group        source                 first seen          status
6694da70c00214bf   8       256   interface  -            runtime                main menu           ok
1a2b3c4d5e6f7081   16      256   interface  fe_u:tl      data\fetlu.b16         -                   ok
...
```

- **hash**: FNV-1a 64 of the original upload (the pack file name).
- **format / size**: 8- or 16-bit source, width (all 256 so far).
- **class**: `interface` or `world`, the same split as the `[Textures] Interface` / `World` switches. The shipped `textures_interface.txt` (TEXTURE_LOADER_PLAN section 4.3a) is generated from this column, so there is one source of truth.
- **group**: textures that are shown together and must be upscaled together (section 5.2), e.g. the six tiles of a menu screen (`fe_u:tl` … `fe_u:br`).
- **source**: the game file it comes from, or `runtime`.
- **first seen**: from the dump's log (area or screen).
- **status**: `ok`, `override` (hand-fixed, section 5.5), `skip` (not worth upscaling: flat colour, placeholder), `todo`.

It holds no pixels, so it is committed and kept up to date like the other docs. Anyone with the game can rebuild the same pack from it.

---

## 5. The pipeline (`tools/hdpack/`)

Python 3 with Pillow and NumPy (the repository's tools already use Python and Pillow), plus an external upscaler that the user installs. One command per step, each one re-runnable, working in a folder outside the repository (`soulbringer-github\hdpack-work\`, never committed).

### 5.1 Extract

- `data\` textures: read the files directly. Runtime textures: from the dump folder.
- Convert to PNG with transparency:
  - 8-bit: through the game's global palette (the one `SetGlobalPalette` receives; the dump saves it as `palette.raw`; `data\RPG.PAL` for offline work), **index 0 = transparent** (as the renderer does: RENDERER_API "Textures");
  - 16-bit A1R5G5B5: 5 bits per channel expanded to 8, the top bit = transparent or opaque.
- **Round-trip check:** converting the PNG back at 1× must give the original bytes exactly (same hash). That proves the conversion before any upscaling.

### 5.2 Prepare: groups, edges and transparency

What makes or breaks the quality of an upscale of game textures:
- **Tiled screens are upscaled as one picture.** The menus are six 256² tiles of one image. Upscaled one by one, each tile's edges come out slightly different and seams show where they meet. So the tiles of a group are stitched into one 768 × 512 image, upscaled, and cut again into six 1024² tiles. (The Nexus pack's main-menu tiles showed no seams in our reduced-size side-by-side check; whether they are seamless at full size is still to be looked at.)
- **Repeating world textures are upscaled as tiles.** A wall or floor texture repeats across a surface; it is upscaled with a border wrapped around from its opposite edge (3 × 3 copies, the centre cut out afterwards) so its edges still meet without a visible line.
- **Transparent areas don't bleed.** Sprite pages (HUD pieces, items, effects) have many separate pictures on a transparent background. Upscalers smear colour across edges, so a dark halo would appear around every sprite. Before upscaling, the colours of the opaque edge pixels are spread outward into the transparent area ("edge padding"). The transparency mask is upscaled separately and turned back into on/off (for `hd\`/`hd_b16\`) or kept smooth (for `hd_32\`).
- The sprite cells themselves are not moved: the game's texture coordinates are fractions of the page (TEXTURE_LOADER_PLAN section 2.3), so each sprite must stay exactly where it was, at 4× scale.

### 5.3 Upscale

- An AI upscaler run from the command line at **4×**, on the user's graphics card. A common choice is Real-ESRGAN (its `ncnn-vulkan` build runs on any modern GPU without Python dependencies); others can be swapped in, since the pipeline just calls a command on a folder of PNGs.
- **Models per class.** Art with hard edges and ornaments (menus, HUD) and organic textures (stone, wood, foliage, skin) upscale best with different models. The manifest's class and group pick the model; settings live in `tools/hdpack/models.txt`.
- **Licences:** the upscaler's code and each model's weights have their own licences (some community models forbid commercial use or require share-alike). Only models whose licence allows this use are listed in `models.txt`, with the licence named next to each.
- Time: about 3,500 textures, roughly a second each on a current GPU, plus the larger stitched groups: about an hour.

### 5.4 Convert into the pack

- Cut the groups again, check every output is exactly 4× its source (1024² for 256²).
- **Colour check against the original:** average colour per region compared with the original. Upscalers can shift colour or brightness slightly; a texture that drifts beyond a threshold is flagged for review, and a global correction applied if the drift is systematic.
- Write three folders, each named by hash:
  - `hd\` (8-bit): each pixel mapped to the nearest colour of the game's palette (index 0 kept for transparent only). Needed for 8-bit textures in the formats the loader reads today; loses colour, which is why `hd_32\` exists.
  - `hd_b16\` (16-bit): truncated to A1R5G5B5 exactly as the renderer does.
  - `hd_32\` (32-bit A8R8G8B8): full colour and smooth transparency, for TEXTURE_LOADER_PLAN phase 3.
  - `hd_dxt\` (DXT1, 512 KB per 1024² texture), added 2026-12-01: the format the loader writes with `[Textures] Compress=1`; pre-compressed files would spare it the compression at load time (~5-7 ms per new texture) and read a quarter of the data. The encoder exists (`dx_from_1555`, `dx_from_8` in src/texture_dxt.inc); a better (slower) fit can be used offline. Larger sources (2048², 4096²) and the offline conversion: TEXTURE_LOADER_PLAN section 9.5 (L4) and 9.8 (Q2).
- Disk: about 5 GB for `hd\` + `hd_b16\` (like the Nexus pack), about 14 GB for `hd_32\` (4 MB per texture).

### 5.5 Review and overrides

- **Contact sheets** per group: original | ours | Nexus (where the Nexus pack has the texture: used for comparison on the user's PC only). Generated as PNG pages to look through, the same way the menu and HUD checks of TEXTURE_LOADER_PLAN section 2.4 were made.
- Textures that come out wrong (typical: text painted into a texture, faces, fine patterns the upscaler turns into noise) get either another model, `skip` (keep the original), or a **hand-made override**: `hdpack-work\overrides\<hash>.png` always wins over the upscaled result, and the manifest marks it `override`.
- In-game check with the measuring and loading builds of TEXTURE_LOADER_PLAN: areas side by side with the Nexus pack and the original.

### 5.6 Pack check

`tools/hdpack/check.py` on any pack folder (ours or the Nexus one): file names valid, sizes exact, coverage per class and per area against the manifest, textures in the pack that the manifest doesn't know. Used for ours before release and to report which textures a pack misses.

---

## 6. Phases

| Phase | What | Exit check |
|---|---|---|
| **0. Backup** (now) | Keep the downloaded Nexus pack and its original archive in a private place outside the repository (e.g. a second drive) | the user has a copy |
| **1. Capture tools** | `tools/hdpack/extract.py` (data files → PNG, the round trip), manifest from `data\` | every `data\` texture extracted, round trip exact for all of them, manifest committed |
| **2. Runtime capture** | `[Debug] TextureDump=1` (TEXTURE_LOADER_PLAN phase 4, moved up to here; **built 2026-12-01** in `src/texture_log.inc`: `<hash>.raw`, `index.txt` with slot, palette, time, screen and pack status, `palette_<id>.raw`), first-seen logging; the playthrough with the dump on | dump covers every area; count of Nexus hashes not yet dumped close to zero; manifest complete |
| **3. Pipeline on a test set** | stitching, edge padding, upscale, convert, contact sheets; a test set of ~50 textures: the main menu, the HUD pages, an inventory screen, item pictures, the jetty and Allis's shack, a town | the user compares original / ours / Nexus on the contact sheets and in game, picks the models |
| **4. Full build** | the whole manifest, overrides for what fails, `check.py` | every `ok` texture built, all checks pass, a long play session with our pack alone |
| **5. Distribution** | the user's decision (section 2); README section "Making the HD pack yourself" if the tools are published for players | |

Phases 1–2 need no upscaler and can run alongside TEXTURE_LOADER_PLAN phases 0–1 (they share the dump code). Phase 3 needs the loader (TEXTURE_LOADER_PLAN phase 1) for the in-game check.

---

## 7. Tests

- **Conversion round trip** (in `tests/replay/replay.py`, on hand-made pixels, no game art): 8-bit through a palette and back, A1R5G5B5 and back: identical bytes, identical FNV-1a hash.
- **Stitch and cut**: a six-tile group stitched and cut again gives the tiles back exactly; sprite positions unchanged at 4×.
- **Edge padding**: transparent pixels get the colour of the nearest opaque one; opaque pixels untouched.
- **Palette mapping and A1R5G5B5 truncation** against values worked out by hand; the truncation matches the renderer's (RENDERER_API "Textures").
- **Manifest**: well-formed, sorted, no duplicate hashes; `textures_interface.txt` generated from it matches the committed one.
- **check.py** on a fake pack (bad names, wrong sizes, unknown hashes).
- With game data (skipped without `SBM_GAME_DIR`): every `data\` texture's round trip is exact.

---

## 8. Open questions

1. Distribution: build-it-yourself only, or also a hosted pack? (user, later)
2. Which upscaler and models (quality per class, licences)? Decided on the phase 3 test set.
3. Do the level textures ever change at runtime (lighting baked in, damage states), so that one area gives several hashes for the same surface? The dump's first-seen log will show it.
4. Is it worth decoding `.ty7` later, to extract level textures without playing (e.g. to rebuild the pack after a game update)? Only if the runtime dump turns out incomplete.
5. Keep the Nexus pack's file names for textures we also make (so either pack replaces the other completely), or prefer ours where both exist? Same names by design (the hash), so "which pack wins" is a loader setting if both are installed: a question for TEXTURE_LOADER_PLAN once our pack exists.
