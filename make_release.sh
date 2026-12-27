#!/bin/sh
# Build and package release/SoulbringerModern-<version>.zip
# Zip layout (extract into the game folder, then run install.bat):
#   install.bat, uninstall.bat, SoulbringerModern.ini, README.txt, SETTINGS.txt (every setting, defaults, recommendations)
#   SoulbringerModern.exe           the launcher (src/launcher, LAUNCHER_PLAN 6.6): lands in the game folder with the zip,
#                                   beside the game's own Soulbringer.exe (never replaced); uninstall.bat removes it
#   SoulbringerModern/D3d7Lib.dll   <- kept in a subfolder so extracting never
#                                      overwrites the game's original renderer
#   SoulbringerModern/sbm_display.asi  the display module ([Display] Mode borderless/windowed, no resolution
#                                      switches); install.bat copies it into scripts\ where DXWrapper loads it
#   HDTextures/README.txt          HD textures: extract an HD texture pack into this folder
#   SoulbringerModern/default_settings.ini  the shipped ini again: descriptions an older player ini lacks (F10 menu, launcher)
#   SoulbringerModern/textures_interface.txt  HD textures: the hashes of the menu/HUD textures ([Textures] Interface)
#   SoulbringerModern/textures_portraits.txt  HD textures: the hashes of the portraits, data\ports\ ([Textures] Portraits)
#   SoulbringerModern/textures_hud.txt        HD textures: the hashes of the HUD's pages tpage73-77 ([Textures] Hud)
#   SoulbringerModern/hud/          the extended HUD's bar art ([Interface] Hud=extended): tpage_wide_A/B.b16, tpage77_wide.b16, README.txt
#   SoulbringerModern/menus/        the widescreen menus' art ([Interface] WideMenus): every page in dist/menus, README.txt
#   SoulbringerModern/fonts/        Cardo-Bold.ttf, Montserrat-ExtraBold.ttf, SoulbringerUncial-Regular.ttf (Eagle Lake, lining figures), MedievalSharp-Regular.ttf, SoulbringerText-Regular.ttf (names, tooltips, journal), SoulbringerCredits-Regular.ttf (credits, GAME OVER), with their OFL texts (HD fonts)
#   SoulbringerModern/dsoal/        DSOAL dsound.dll + OpenAL Soft dsoal-aldrv.dll (EAX, third_party/dsoal), licences, README.md;
#                                   install.bat copies the two DLLs into the game folder
#   SoulbringerModern/dxwrapper/    DXWrapper ddraw.dll (stub) + dxwrapper.dll + dxwrapper.ini (settings for Soulbringer) (third_party/dxwrapper), License.txt, README.md;
#                                   install.bat copies them into the game folder if there is no ddraw.dll (the ini only if there is none)
set -e
cd "$(dirname "$0")"
sh ./build.sh
VER=$(sed -n 's/^#define SBM_VERSION "\(.*\)"/\1/p' src/soulbringer_modern.c)
OUT=release/SoulbringerModern-$VER
rm -rf "$OUT" "$OUT.zip"
mkdir -p "$OUT/SoulbringerModern"
cp build/D3d7Lib.dll "$OUT/SoulbringerModern/"
cp build/sbm_display.asi "$OUT/SoulbringerModern/"   # the display module (docs/DISPLAY_MODE_PLAN.md), loaded by DXWrapper (LoadPlugins = 1)
cp dist/textures_interface.txt "$OUT/SoulbringerModern/"   # HD textures: which hashes are menus/HUD ([Textures] Interface); hashes and game file names only
cp dist/textures_portraits.txt "$OUT/SoulbringerModern/"   # HD textures: which hashes are portraits ([Textures] Portraits, 2026-12-26)
cp dist/textures_hud.txt "$OUT/SoulbringerModern/"         # HD textures: which hashes are the HUD's pages ([Textures] Hud, 2026-12-26)
mkdir -p "$OUT/SoulbringerModern/hud"
cp dist/hud/tpage_wide_A.b16 dist/hud/tpage_wide_B.b16 dist/hud/tpage77_wide.b16 "$OUT/SoulbringerModern/hud/"   # the extended HUD's bar (user, 2026-12-06: the art ships with the mod)
sed 's/\r*$/\r/' dist/hud/README.txt > "$OUT/SoulbringerModern/hud/README.txt"   # CRLF, like README.txt
mkdir -p "$OUT/SoulbringerModern/menus"
cp dist/menus/*.b16 "$OUT/SoulbringerModern/menus/"   # the widescreen menus (user, 2026-12-14 and 2026-12-16: the art ships with the mod)
sed 's/\r*$/\r/' dist/menus/README.txt > "$OUT/SoulbringerModern/menus/README.txt"   # CRLF, like README.txt
mkdir -p "$OUT/SoulbringerModern/fonts"
cp dist/fonts/Cardo-Bold.ttf dist/fonts/Cardo-OFL.txt dist/fonts/Montserrat-ExtraBold.ttf dist/fonts/Montserrat-OFL.txt \
   dist/fonts/SoulbringerUncial-Regular.ttf dist/fonts/SoulbringerUncial-OFL.txt dist/fonts/MedievalSharp-Regular.ttf dist/fonts/MedievalSharp-OFL.txt dist/fonts/SoulbringerText-Regular.ttf dist/fonts/SoulbringerText-OFL.txt dist/fonts/SoulbringerCredits-Regular.ttf dist/fonts/SoulbringerCredits-OFL.txt "$OUT/SoulbringerModern/fonts/"   # HD fonts (SIL OFL: licence travels with the font)
# DSOAL (EAX), third_party/dsoal: kept in a subfolder like the DLL; install.bat copies the two DLLs into the game folder
mkdir -p "$OUT/SoulbringerModern/dsoal/Documentation"
cp third_party/dsoal/dsound.dll third_party/dsoal/dsoal-aldrv.dll third_party/dsoal/README.md "$OUT/SoulbringerModern/dsoal/"
cp third_party/dsoal/Documentation/*.txt "$OUT/SoulbringerModern/dsoal/Documentation/"   # licences travel with the files (LGPL)
mkdir -p "$OUT/SoulbringerModern/dxwrapper"
cp third_party/dxwrapper/ddraw.dll third_party/dxwrapper/dxwrapper.dll third_party/dxwrapper/License.txt third_party/dxwrapper/README.md "$OUT/SoulbringerModern/dxwrapper/"
sed 's/\r*$/\r/' third_party/dxwrapper/dxwrapper.ini > "$OUT/SoulbringerModern/dxwrapper/dxwrapper.ini"   # CRLF, like the game's other ini files
cp dist/install.bat dist/uninstall.bat dist/SoulbringerModern.ini "$OUT/"
cp dist/SoulbringerModern.ini "$OUT/SoulbringerModern/default_settings.ini"   # the settings' descriptions an older player ini lacks (F10 menu, launcher; 2026-12-24)
cp build/SoulbringerModern.exe "$OUT/"   # the launcher (user, 2026-12-19: in the release)
mkdir -p "$OUT/HDTextures"   # HD textures: the folder a texture pack is extracted into (texture_log.inc tl_find_pack)
sed 's/\r*$/\r/' dist/HDTextures/README.txt > "$OUT/HDTextures/README.txt"   # CRLF, like README.txt
sed 's/\r*$/\r/' dist/README.txt > "$OUT/README.txt"   # CRLF once, whether the checkout has LF or CRLF
sed 's/\r*$/\r/' dist/SETTINGS.txt > "$OUT/SETTINGS.txt"   # the settings reference sheet, CRLF like README.txt
(cd "$OUT" && "${PYTHON:-python3}" -c "import zipfile,os;z=zipfile.ZipFile('../SoulbringerModern-$VER.zip','w',zipfile.ZIP_DEFLATED);[z.write(os.path.join(r,f),os.path.relpath(os.path.join(r,f),'.')) for r,_,fs in os.walk('.') for f in fs];z.close()")
echo "packaged release/SoulbringerModern-$VER.zip"
