#!/bin/sh
# Build D3d7Lib.dll (32-bit) with LLVM: clang, lld-link, llvm-dlltool, python3 (or $PYTHON).
# Works on Linux, macOS and Windows (Git Bash / MSYS2). No Windows SDK needed.
set -e
cd "$(dirname "$0")"
mkdir -p build
"${PYTHON:-python3}" src/gen_stubs.py build
llvm-dlltool -m i386 -k -d src/imports/kernel32.def -l build/kernel32.lib
llvm-dlltool -m i386 -k -d src/imports/user32.def   -l build/user32.lib
clang -target i686-pc-windows-msvc -O2 -ffreestanding -fno-builtin -fno-stack-protector -mno-stack-arg-probe \
      -mno-sse -mno-mmx -march=i686 -Wall -Wno-misleading-indentation \
      -Ibuild -Isrc -c src/soulbringer_modern.c -o build/soulbringer_modern.obj
# lld-link options written as -opt (same as /opt) so Git Bash does not rewrite them as paths
lld-link -dll -nodefaultlib -entry:DllMain -machine:x86 -safeseh:no -dynamicbase \
      -subsystem:windows -def:build/soulbringer_modern.def -out:build/D3d7Lib.dll \
      build/soulbringer_modern.obj build/kernel32.lib build/user32.lib
echo "built build/D3d7Lib.dll"
# the early display module (docs/DISPLAY_MODE_PLAN.md): build/sbm_display.asi, loaded by DXWrapper (LoadPlugins)
llvm-dlltool -m i386 -k -d src/display/kernel32.def -l build/display_kernel32.lib
llvm-dlltool -m i386 -k -d src/display/user32.def   -l build/display_user32.lib
clang -target i686-pc-windows-msvc -O2 -ffreestanding -fno-builtin -fno-stack-protector -mno-stack-arg-probe       -mno-sse -mno-mmx -march=i686 -fno-omit-frame-pointer -Wall       -Isrc/display -c src/display/sbm_display.c -o build/sbm_display.obj
lld-link -dll -nodefaultlib -entry:DllMain -machine:x86 -safeseh:no -dynamicbase -subsystem:windows       -out:build/sbm_display.asi build/sbm_display.obj build/display_kernel32.lib build/display_user32.lib
echo "built build/sbm_display.asi"
# the launcher (docs/LAUNCHER_PLAN.md step E): build/SoulbringerModern.exe, standard Windows controls,
# the launcher banner (docs/launcher_banner.png) and icon as resources
V=$(sed -n 's/^#define SBM_VERSION "\([0-9.]*\)".*/\1/p' src/soulbringer_modern.c)
V1=$(echo "$V" | cut -d. -f1); V2=$(echo "$V" | cut -d. -f2); V3=$(echo "$V" | cut -d. -f3)
for l in kernel32 user32 gdi32 comctl32 ole32; do
    llvm-dlltool -m i386 -k -d src/launcher/$l.def -l build/launcher_$l.lib
done
cp docs/launcher_banner.png src/launcher/sbm_launcher.ico src/launcher/sbm_launcher.manifest build/
llvm-rc -DSBM_V1=$V1 -DSBM_V2=$V2 -DSBM_V3=${V3:-0} "-DSBM_VERSION_STR=\"$V\"" -I build -fo build/sbm_launcher.res src/launcher/sbm_launcher.rc
clang -target i686-pc-windows-msvc -O2 -ffreestanding -fno-builtin -fno-stack-protector -mno-stack-arg-probe \
      -mno-sse -mno-mmx -march=i686 -Wall "-DSBM_VERSION=\"$V\"" -c src/launcher/sbm_launcher.c -o build/sbm_launcher.obj
lld-link -nodefaultlib -entry:start -machine:x86 -safeseh:no -dynamicbase -nxcompat -subsystem:windows,6.0 \
      -out:build/SoulbringerModern.exe build/sbm_launcher.obj build/sbm_launcher.res \
      build/launcher_kernel32.lib build/launcher_user32.lib build/launcher_gdi32.lib build/launcher_comctl32.lib build/launcher_ole32.lib
echo "built build/SoulbringerModern.exe"
