Soulbringer Modern - fixes for Soulbringer on modern PCs

INSTALL
  1. Extract this zip into your Soulbringer folder (the one containing
     SoulbringeVC.exe). Steam: ...\steamapps\common\Soulbringer
  2. Run install.bat (double-click it). Under C:\Program Files (x86)
     Windows asks for administrator rights: say yes, and the installer
     continues in a new window.
     If nothing seems to happen: extract the whole zip first (install.bat
     does not work from inside the zip). If Windows says "Windows protected
     your PC", choose More info, then Run anyway (or before extracting:
     right-click the zip, Properties, tick Unblock).
     Windows 11: if messages say "Part of this app has been blocked ...
     we can't confirm who published D3d7Lib_orig.dll" (or patch.dll), that
     is Smart App Control. It blocks the game's own files too (patch.dll is
     GOG's), not only this mod's. Turn it off in Windows Security, App &
     browser control, Smart App Control settings: Off. On some Windows 11
     versions it cannot be turned on again without resetting Windows.
  3. Start the game with SoulbringerModern.exe, the Soulbringer Modern
     launcher (in the game folder; experimental). On its first start it
     finds the game's DirectX 7 renderer and your native resolution by
     itself. It chooses the monitor, resolution and display mode, shows the
     mod's settings in tabs, checks the install, and starts the game with
     Play. Its Saves tab deletes saves, which the game cannot (the files
     are moved to SoulbringerModern\deleted_saves, not erased).
  4. With EAX working, "EAX 2.0 on" (tagged DSOAL) shows for 5 seconds.
  5. GOG Galaxy and Steam start the game's own launcher. To start ours:
     Steam: right-click the game, Properties, General, Launch Options, and
     enter (with the quotes, your own game folder):
       "D:\SteamLibrary\steamapps\common\Soulbringer\SoulbringerModern.exe" %command%
     Play then starts our launcher, and Steam still counts your playtime.
     GOG Galaxy: add SoulbringerModern.exe as another executable (the
     game's Manage installation, Configure). The game's own launcher
     (Soulbringer.exe) still works with the mod: there, pick a renderer
     whose name starts with "Dx7:" (not "Dx6:"), your native resolution,
     and EAX off.

  Updating: back up your SoulbringerModern.ini first (this zip contains the
  default one), extract over the old version, run install.bat again.

  Most systems need a DirectDraw wrapper to run the game: install.bat puts
  the bundled DXWrapper (ddraw.dll and dxwrapper.dll) in the game folder if
  there is no ddraw.dll yet; a ddraw.dll you already have is kept. A
  DDrawCompat that an earlier Soulbringer Modern installed is replaced:
  under DDrawCompat the game crashed (Windows names ai.dll), with DXWrapper
  it did not. If you added DDrawCompat yourself, remove its ddraw.dll and
  run install.bat again. Its
  settings file, dxwrapper.ini, set up for Soulbringer (one CPU core, which
  the game needs; v-sync; 60 FPS limit, as the game runs too fast above 60;
  DPI awareness), is added if there is none (delete an older one to get
  these settings). Do not set a Windows compatibility mode on the game exe.
  If the game closes at once on start while a new copy of it works,
  Windows has stored a compatibility fix for that folder: see README.md,
  Troubleshooting.
  Without DXWrapper: "install.bat noddraw".

  Display: install.bat also puts the display module, sbm_display.asi, in
  the game's scripts folder, where DXWrapper loads it (LoadPlugins = 1 in
  dxwrapper.ini; install.bat sets it in a dxwrapper.ini it installed
  earlier, and tells you if yours has it off). It shows the game borderless
  (the default) or in a window, without the screen changing resolution for
  the intro videos and the menu: [Display] Mode in SoulbringerModern.ini.
  Mode=exclusive is the classic fullscreen (DXWrapper alone; the screen
  then changes resolution for the videos and the menu).

  EAX (reverb that changes with the place): install.bat also copies DSOAL's
  dsound.dll and dsoal-aldrv.dll into the game folder; the game then turns
  its own EAX on, and a banner after the start says "EAX 2.0 on" (DSOAL).
  Keep the launcher's EAX option off. An existing dsound.dll that is not
  Soulbringer Modern's is left alone. Without EAX: run "install.bat noeax".
  DSOAL needs the Microsoft Visual C++ 2015-2022 Redistributable, x86
  (32-bit), also on 64-bit Windows; it is not included. If it is missing,
  install.bat says so and leaves DSOAL out; install it from
  https://aka.ms/vs/17/release/vc_redist.x86.exe and run install.bat again.

UNINSTALL
  Run uninstall.bat. The original renderer is restored, the display module
  and SoulbringerModern.exe are removed, and DXWrapper and DSOAL are removed if install.bat put them
  there (files you had before install.bat are never removed).

SETTINGS
  SETTINGS.txt lists every setting (this mod's, DXWrapper's and the
  launcher's) with its default and what we recommend.
  F10 in the game (experimental) opens the settings menu: tabs Graphics,
  Interface, Text, Font fixes, Fixes, HUD fixes, Textures, Sound and About. Changes
  are saved at once; "next start" ones apply when the game starts again.
  The Graphics tab also writes DXWrapper's anti-aliasing, anisotropic
  filtering, v-sync and FPS counter to dxwrapper.ini.
  Or edit SoulbringerModern.ini (each option is explained inside):
    [Display]    Widescreen (1 = native widescreen), Mode (borderless, windowed
                 or exclusive), Monitor (empty = the main monitor, or a
                 name such as DISPLAY2), Brightness (10-300 %; in the game
                 F2 darker, F3 brighter)
    [Interface]  Layout (1 = menus at 4:3 with black bars, HUD re-placed),
                 Hud (split | right | extended | center | stretched),
                 WideMenus (experimental: 1 = some menus in 16:9),
                 CursorSize, MouseSpeed (percent; 200 suits 4K), CameraSpeed,
                 Subtitles (the language of all the game's text), Voices
                 (the language of the spoken lines: the game has only
                 English voices; copy data\wavs\vo\<language> from your
                 own retail copy, e.g. data\wavs\vo\spanish, then choose
                 it; lines the folder lacks stay English)
    [Text]       Size = size of all text in percent (default 100, the
                 game's own; raise it for your screen: 200 suits 4K), and
                 optional sizes by category (Menus, Screens, Game) and
                 screen in the same section (0 = follow the level above)
    [Fonts]      All = Sharp (every game font redrawn sharp) or Original,
                 and optionally one choice per font
    [FontFixes]  how letters are spaced and placed (experimental, 1 = on),
                 by font. All fonts: WideTextLines (one line of text keeps
                 the game's letter spacing on wide screens instead of
                 crowding together), EvenLetterHeights (every letter of
                 enlarged text the same height on one line, also at 250).
                 Menu font: MenuSpacing (f and j overlap their neighbours
                 as the font intends, no gaps around them). Interface
                 font: InterfaceSpacing (even gaps in stats, numbers and
                 HUD move labels). Names and Tooltips fonts:
                 NamesTooltipsSpacing (even gaps in tooltips, place
                 names, names and messages)
    [Textures]   HD textures (needs an HD pack, see below): Interface
                 (menus, HUD, item pictures), World (everything else),
                 Compress (1 = compressed, the default: less memory, faster loading),
                 DiskCache (compressed textures kept on disk for fast loading),
                 MaxSize (largest HD texture: 2048, or 1024 for laptops),
                 PackDir (an HD pack in another folder), ReserveMB
                 (memory always left free for the game); FullColor
                 (experimental, works without a pack: 1 = the game's own
                 textures in all their colors, about 32 MB more memory)
    [Sound]      EaxNotice = 5: with DSOAL in the game folder, show for
                 5 seconds whether EAX is on (seconds, 0 = never)
    [Fixes]      PathfindingFix = 1 (experimental): the ferryman Allis
                 walks down the road with you at the start instead of
                 around his hut;
                 LongText (experimental: 1 = long item descriptions drawn
                 whole and in their box on wide screens);
                 HudOrbTops (experimental: 1 = the orb tops as sharp as
                 the rest of the bar and lined up with it); HudTexels
                 (experimental: 1 = the HUD pieces show all their pixels
                 and line up with each other); MenuTexels (experimental:
                 1 = the same for the menu screens); MenuHudOrbs (experimental:
                 1 = the bar's orbs on the inventory and character screens
                 as sharp as the bar, and the spell book's selected orb, name box and move slots); MenuButtons (experimental: 1 = the
                 character screen's - and + centred in their sockets);
                 ItemNumbers (experimental: 1 = prices and counts in
                 front of the items, not behind them);
                 TextureEdges (experimental, off) removes thin lines along
                 the edges of some world textures.
                 SharpMovementTrail (experimental, off) sharpens new movement
                 paths independently of the cursor and character settings.
                 SharpPlayer and SharpNPCs (experimental, both off)
                 sharpen enlarged player and NPC textures independently.
                 SharpCursor (experimental, off) sharpens animated pointers
                 at the existing CursorSize in the widescreen layout.
                 OptionsScreen (experimental, off) sharpens Options controls
                 and scales text movement when pressed.
                 HudCompass (experimental, off: 1 = the
                 compass as sharp as the bar); DialogBoxes (experimental, on by
                 default) sharpens Quit and Load boxes. Pressing a button
                 dims its light and lowers its label.
    [Debug]      Log (developer log in SoulbringerModern\logs, leave at 0;
                 with Log=1 F11 saves a screenshot to the Screenshots
                 folder; FrameCapture=1 adds frame captures, FontDump=1
                 font texture dumps), Stock, and
                 troubleshooting switches
  Settings files from earlier 0.2.0 development builds are not read any
  more: replace yours with the one in this zip.

HD TEXTURES (in testing)
  Replacement textures four times the game's size, from an HD texture
  pack that is not included: "HD Textures" by HelloKittyDeathMachine,
  https://www.nexusmods.com/soulbringer/mods/2
  Copy the pack's hd and hd_b16 folders into the HDTextures folder in the
  game folder (see HDTextures\README.txt). Its DLLs are not needed: do NOT
  copy its d3d7lib.dll / d3d7lib_orig.dll into the game folder (they would
  replace Soulbringer Modern's renderer; run install.bat again if that
  happened). They are kept compressed ([Textures] Compress=1, the
  default): less memory and much faster loading. Each texture is
  compressed once and kept in SoulbringerModern\texture_cache (about
  0.5 MB each, up to ~1.6 GB for a whole pack; [Textures] DiskCache=0 turns
  it off, and the folder can be deleted at any time). Packs with 2048 or
  4096 textures work too: [Textures] MaxSize (default 2048) is the largest
  used; larger textures are reduced to it (1024 suits laptops and
  integrated graphics). Without a pack, the
  [Textures] settings do nothing.

KNOWN ISSUES
  Development build, tested at 3840x2160 (16:9). Supported screen shapes:
  4:3 and 16:9; on a 21:9 screen choose the 16:9 resolution of the same
  height (3440x1440 -> 2560x1440) in the launcher. Fixed panels such as the
  options menu can cut off text that is too large. Never delete the folders
  in data\save (save0 ... save6, save-1, save-2): the game cannot save
  without them. The Steam overlay (Shift+Tab) does not open in game when
  the game is started through SoulbringerModern.exe.
  Exclusive fullscreen ([Display] Mode=exclusive, or LoadPlugins = 0 in
  dxwrapper.ini): do not alt-tab, press the Windows key or minimise the
  game. It can crash when you return to it, also with DXWrapper's default
  settings. To switch to other programs while playing, use Mode=borderless
  (the default) or Mode=windowed.
  See the project's GitHub page. If something looks wrong, try in this
  order: [FontFixes] HideSpaceQuads=0, [Debug] HudMouse=0, [Fonts] All=Original, [Debug] TextHook=0,
  [Interface] Hud=stretched, [Interface] Layout=0, [Textures] Compress=0,
  [Textures] Interface=0 and World=0. [Debug] Stock=1 turns everything off.

FONTS
  SoulbringerModern\fonts\Cardo-Bold.ttf is Cardo by David J. Perry, used
  under the SIL Open Font License 1.1 (Cardo-OFL.txt next to it). It is used
  by [Fonts] Tooltips/Journal=Cardo only and is not installed in Windows.
  SoulbringerModern\fonts\Montserrat-ExtraBold.ttf is Montserrat by the
  Montserrat Project Authors, SIL Open Font License 1.1 (Montserrat-OFL.txt),
  used by [Fonts] Interface and Numbers, not installed in Windows.
  SoulbringerModern\fonts\SoulbringerCredits-Regular.ttf (Soulbringer
  Credits, an upscale of the game's credits letters) is by the Soulbringer
  Modern contributors, SIL Open Font License 1.1 (SoulbringerCredits-OFL.txt),
  used by [Fonts] Credits, not installed in Windows.
  SoulbringerModern\fonts\SoulbringerUncial-Regular.ttf is a modified
  version of Eagle Lake by Brian J. Bonislawsky (Astigmatic), with lining
  figures, and MedievalSharp-Regular.ttf is MedievalSharp by wmk69, both SIL
  Open Font License 1.1 (SoulbringerUncial-OFL.txt, MedievalSharp-OFL.txt),
  used by [Fonts] Menu only, not installed in Windows.
  SoulbringerModern\fonts\SoulbringerText-Regular.ttf (Soulbringer Text) is
  an upscaled outline version of the game's text font (names, tooltips,
  journal) made for this project, SIL Open Font License 1.1
  (SoulbringerText-OFL.txt), used by [Fonts] Names, Tooltips and Journal.

DXWRAPPER
  SoulbringerModern\dxwrapper\ddraw.dll and dxwrapper.dll are DXWrapper
  1.9.8700.25 by Elisha Riedlinger, unmodified; licence notice in
  License.txt next to them: https://github.com/elishacloud/dxwrapper

DSOAL
  SoulbringerModern\dsoal\dsound.dll is DSOAL and dsoal-aldrv.dll is
  OpenAL Soft, by Chris Robinson (kcat) and contributors, unmodified, GNU
  LGPL (licences in SoulbringerModern\dsoal\Documentation, versions in its
  README.md). Their source code is attached to every Soulbringer Modern
  release and at https://github.com/kcat/dsoal and
  https://github.com/kcat/openal-soft

Source, documentation and issues: see the project's GitHub page.
