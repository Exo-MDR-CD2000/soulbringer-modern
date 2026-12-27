Soulbringer Modern - HD textures

This folder is where Soulbringer Modern looks for an HD texture pack. With
one here, the game shows its textures four times the game's size in place
of the game's own.

  1. Download "HD Textures" by HelloKittyDeathMachine from Nexus Mods:
     https://www.nexusmods.com/soulbringer/mods/2
  2. Copy the pack's "hd" and "hd_b16" folders into this folder, as they
     are, so that you have:
        HDTextures\hd\       (1,326 .raw files)
        HDTextures\hd_b16\   (1,894 .raw files)
  3. Start the game. Nothing else to do.

The pack's d3d7lib.dll and d3d7lib_orig.dll are not needed. Do NOT copy
them into the game folder: they would replace Soulbringer Modern's
renderer (if that happened, run install.bat again).

Settings in SoulbringerModern.ini, [Textures]:
  Interface=1   HD for menus and item pictures (0 = the game's own)
  Hud=1         HD for the HUD: the bottom bar, its orbs and gauges, the
                action column (0 = the game's own); see "The extended HUD
                in HD" below
  Portraits=0   HD character portraits (conversations and the HUD);
                0 = the game's own (the default), 1 = the pack's
  World=1       HD for everything else
  Compress=1    the default: keep HD textures compressed (much less memory,
                much faster loading, almost no visible difference);
                0 = uncompressed
  MaxSize=2048  the largest HD texture (1024, 2048 or 4096); packs with
                larger textures are reduced to it as they load
  DiskCache=1   with Compress=1: each texture compressed once and kept in
                SoulbringerModern\texture_cache (0.5 MB each), so later
                loads skip the compression
  PackDir=      empty = this folder; or the folder of a pack kept
                elsewhere (full path, or relative to the game folder)
  ReserveMB=384 memory always left free for the game; raise it only if
                the game runs out of memory with HD textures

To remove the HD textures, delete hd and hd_b16 from this folder (or set
Interface=0, Hud=0 and World=0). uninstall.bat leaves this folder alone.

The extended HUD in HD
----------------------
The extended HUD ([Interface] Hud=extended) is Soulbringer Modern's own
bar, so no texture pack has an HD version of it. With Hud=1 the mod makes
one when the game starts, in this order:

  1. Your own HD art, if this folder has a "hud" folder with
        hud\wide_bar.raw     the bar
        hud\wide_fills.raw   the gauge fills
     (made as described below).
  2. Otherwise it is rebuilt from the pack's own HUD textures (the pack's
     upscaled tpage74 and tpage77), piece by piece just as the mod builds
     the normal extended bar from the game's. Nothing to do: it happens by
     itself with the pack installed. Joins where pieces meet may show,
     because the pack's artist upscaled the pieces separately.
  3. Without either, the extended bar as shipped (the game's size).

Making your own HD extended bar (for artists):
  a. Export the bar as pictures (needs Python 3 and Pillow,
     "pip install pillow"; the tool is in the mod's source code,
     tools\hud_art.py):
        python hud_art.py export <game>\SoulbringerModern\hud <folder>
     This writes wide_bar.png (1024 x 80) and wide_fills.png (265 x 30:
     the health fill in rows 0-14, the mana fill in rows 15-29).
  b. Upscale both by the same factor: 2, 4 (recommended, as the pack),
     8 or 16. At 4x: wide_bar.png 4096 x 320, wide_fills.png 1060 x 120.
     Keep the transparent parts transparent (the world shows through
     them) and keep everything where it is: the mod draws the bar in the
     same places, only sharper.
  c. Turn them into the mod's files:
        python hud_art.py import wide_bar.png wide_fills.png <folder>
     and copy wide_bar.raw and wide_fills.raw into HDTextures\hud\.
  d. Start the game. With [Debug] Log=1 the log says "widehud: HD bar
     from ...". Art larger than MaxSize allows (4x with MaxSize=2048) is
     reduced as it loads.

Memory: the HD extended bar is one texture of 2048 x 2048 at 4x: 2 MB with
Compress=1 (the default), 16 MB with Compress=0.
