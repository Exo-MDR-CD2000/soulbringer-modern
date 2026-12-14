#!/bin/sh
# Windows smoke test of build/SoulbringerModern.exe (docs/LAUNCHER_PLAN.md section 7). Run after ./build.sh.
# - the plain-C core's offline test (with the shipped ini's round trips);
# - the imports are exactly tests/launcher/imports.txt (6.7: a new import fails the test);
# - --write-config in a scratch game folder with a scratch APPDATA: LauncherConfig.ini written as
#   GOG's patch.dll writes it, data\devopt.ini created (20 bytes), SoulbringerModern.ini unchanged
#   (main monitor, mode as read), a [Display] Monitor kept.
# The real %APPDATA% and the game folders are never touched. Prints ALL PASSED or the failures.
set -e
cd "$(dirname "$0")/../.."
fail=0
ok() { echo "ok: $1"; }
bad() { echo "FAIL: $1"; fail=1; }
${CC:-clang} -O1 tests/launcher/test_launcher_core.c -o build/test_launcher_core.exe
./build/test_launcher_core.exe dist/SoulbringerModern.ini third_party/dxwrapper/dxwrapper.ini | tail -1 | grep -q "ALL PASSED" && ok "core" || bad "core"
llvm-objdump -p build/SoulbringerModern.exe | awk '/DLL Name:/{d=$3} /^ +[0-9]+ +[A-Za-z_]/{print d, $2}' | sort > build/launcher_imports.txt
diff -u tests/launcher/imports.txt build/launcher_imports.txt > /dev/null && ok "imports" || { bad "imports (diff tests/launcher/imports.txt build/launcher_imports.txt)"; }
T=build/launcher_smoke; rm -rf "$T"; mkdir -p "$T/game/data/Stealth/Render" "$T/game/scripts" "$T/appdata/GOG/SoulBringer"
cp build/SoulbringerModern.exe dist/SoulbringerModern.ini third_party/dxwrapper/dxwrapper.ini "$T/game/"
: > "$T/game/SoulbringeVCnoeax.exe"; : > "$T/game/data/Stealth/Render/D3d7Lib_orig.dll"; : > "$T/game/scripts/sbm_display.asi"
printf '[Launcher]\nDevice=13\nGraphicsMode=39\nTexelCenter=0\nEAX=1\nSpinCD=0\n' > "$T/appdata/GOG/SoulBringer/LauncherConfig.ini"
cp "$T/game/SoulbringerModern.ini" "$T/ini_before"
( cd "$T/game" && APPDATA="$(cygpath -w "$PWD/../appdata" 2>/dev/null || echo "$PWD/../appdata")" ./SoulbringerModern.exe --write-config ) && ok "--write-config ran" || bad "--write-config exit code"
printf '[Launcher]\r\nDevice=13\r\nGraphicsMode=39\r\nTexelCenter=0\r\nEAX=0\r\nSpinCD=0\r\n' > "$T/expect_cfg"
cmp -s "$T/expect_cfg" "$T/appdata/GOG/SoulBringer/LauncherConfig.ini" && ok "LauncherConfig.ini as patch.dll writes it (EAX=0)" || bad "LauncherConfig.ini"
[ -f "$T/appdata/GOG/SoulBringer/LauncherConfig.ini.before-launcher" ] && ok "LauncherConfig.ini backed up once" || bad "LauncherConfig.ini backup"
[ "$(wc -c < "$T/game/data/devopt.ini")" -eq 20 ] && ok "devopt.ini created" || bad "devopt.ini"
cmp -s "$T/ini_before" "$T/game/SoulbringerModern.ini" && ok "SoulbringerModern.ini unchanged" || bad "SoulbringerModern.ini changed"
# a monitor chosen earlier stays as it is
sed 's/^Mode=borderless/Mode=windowed\r\nMonitor=\\\\.\\DISPLAY3/' "$T/ini_before" > "$T/game/SoulbringerModern.ini"
cp "$T/game/SoulbringerModern.ini" "$T/ini_mon"
( cd "$T/game" && APPDATA="$(cygpath -w "$PWD/../appdata" 2>/dev/null || echo "$PWD/../appdata")" ./SoulbringerModern.exe --write-config )
cmp -s "$T/ini_mon" "$T/game/SoulbringerModern.ini" && ok "[Display] Mode/Monitor kept" || bad "[Display] Monitor changed"
# devices.txt (E2): the last start's size kept on the T&L device of a real driver (Device 14 -> 13, its 1920x1080 = mode 4)
mkdir -p "$T/game/SoulbringerModern"; cp tests/data/launcher_devices_2026-12-12.txt "$T/game/SoulbringerModern/devices.txt"
printf '[Launcher]\r\nDevice=15\r\nGraphicsMode=1\r\nTexelCenter=0\r\nEAX=0\r\nSpinCD=0\r\n' > "$T/appdata/GOG/SoulBringer/LauncherConfig.ini"
sed -i 's/^Mode=windowed/Mode=borderless/' "$T/game/SoulbringerModern.ini"; sed -i '/^Monitor=/d' "$T/game/SoulbringerModern.ini"
( cd "$T/game" && APPDATA="$(cygpath -w "$PWD/../appdata" 2>/dev/null || echo "$PWD/../appdata")" ./SoulbringerModern.exe --write-config )
grep -q "^Device=13" "$T/appdata/GOG/SoulBringer/LauncherConfig.ini" && ok "devices.txt: Device 13 (T&L of a real driver)" || bad "devices.txt Device"
grep -q "^GraphicsMode=[0-9]" "$T/appdata/GOG/SoulBringer/LauncherConfig.ini" && ok "devices.txt: a GraphicsMode" || bad "devices.txt GraphicsMode"
printf '[Launcher]\r\nDevice=13\r\nGraphicsMode=4\r\nTexelCenter=0\r\nEAX=0\r\nSpinCD=0\r\n' > "$T/appdata/GOG/SoulBringer/LauncherConfig.ini"
cp "$T/appdata/GOG/SoulBringer/LauncherConfig.ini" "$T/cfg13_4"
( cd "$T/game" && APPDATA="$(cygpath -w "$PWD/../appdata" 2>/dev/null || echo "$PWD/../appdata")" ./SoulbringerModern.exe --write-config )
cmp -s "$T/cfg13_4" "$T/appdata/GOG/SoulBringer/LauncherConfig.ini" && ok "devices.txt: the last start's 1920x1080 (13/4) kept" || bad "13/4 changed"
# no LauncherConfig.ini: created from devices.txt
rm -f "$T/appdata/GOG/SoulBringer/LauncherConfig.ini"
( cd "$T/game" && APPDATA="$(cygpath -w "$PWD/../appdata" 2>/dev/null || echo "$PWD/../appdata")" ./SoulbringerModern.exe --write-config )
grep -q "^Device=13" "$T/appdata/GOG/SoulBringer/LauncherConfig.ini" 2>/dev/null && [ "$(wc -c < "$T/appdata/GOG/SoulBringer/LauncherConfig.ini")" -ge 70 ] && ok "LauncherConfig.ini created from devices.txt" || bad "LauncherConfig.ini not created"
[ $fail = 0 ] && echo "ALL PASSED" || { echo "FAILED"; exit 1; }
