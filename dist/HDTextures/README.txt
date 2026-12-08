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
  Interface=1   HD for menus, HUD and item pictures (0 = the game's own)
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
Interface=0 and World=0). uninstall.bat leaves this folder alone.
