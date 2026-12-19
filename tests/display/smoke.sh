#!/bin/sh
# Smoke test of the display module (Windows only: it loads build/sbm_display.asi into a test program).
# Run ./build.sh first. Prints "display smoke: ALL PASSED" or the failures.
set -e
cd "$(dirname "$0")/../.."
out=build/display_smoke
rm -rf "$out"; mkdir -p "$out"
printf 'LIBRARY KERNEL32.dll\nEXPORTS\nLoadLibraryA@4\nGetProcAddress@8\nExitProcess@4\nSleep@4\nCreateFileA@28\nReadFile@20\nCloseHandle@4\nGetPrivateProfileIntA@16\nWritePrivateProfileStringA@16\n' > "$out/k32.def"
printf 'LIBRARY USER32.dll\nEXPORTS\nCreateWindowExA@48\nSetWindowPos@28\nShowWindow@8\nSetWindowLongA@12\nDestroyWindow@4\nEnumDisplaySettingsA@12\nChangeDisplaySettingsExA@20\nGetWindowLongA@8\nGetWindowRect@8\nSendMessageA@16\nCallWindowProcA@20\nShowCursor@4\nGetClientRect@8\nMonitorFromWindow@8\nGetMonitorInfoA@8\nGetDC@4\nReleaseDC@8\nPeekMessageA@20\nDispatchMessageA@4\nSetCursorPos@8\nGetCursorPos@4\nClientToScreen@8\nGetForegroundWindow@0\n' > "$out/u32.def"
printf 'LIBRARY GDI32.dll\nEXPORTS\nCreateCompatibleDC@4\nCreateCompatibleBitmap@12\nSelectObject@8\nPatBlt@24\nStretchBlt@44\n' > "$out/g32.def"
llvm-dlltool -m i386 -k -d "$out/g32.def" -l "$out/g32.lib"
llvm-dlltool -m i386 -k -d "$out/k32.def" -l "$out/k32.lib"
llvm-dlltool -m i386 -k -d "$out/u32.def" -l "$out/u32.lib"
clang -target i686-pc-windows-msvc -O1 -ffreestanding -fno-builtin -fno-stack-protector -mno-stack-arg-probe -Wall \
      -c tests/display/smoke.c -o "$out/smoke.obj"
lld-link -nodefaultlib -entry:start -machine:x86 -safeseh:no -subsystem:console -out:"$out/test_display.exe" \
      "$out/smoke.obj" "$out/k32.lib" "$out/u32.lib" "$out/g32.lib"
cp build/sbm_display.asi "$out/"
printf '[Debug]\r\nDisplayLog=1\r\n' > "$out/SoulbringerModern.ini"   # no [Display] Mode: borderless, the default
rc=0; (cd "$out" && ./test_display.exe) || rc=$?
log=$(cat "$out"/SoulbringerModern/logs/*_display.log 2>/dev/null || true)
ok=1
[ $rc -eq 0 ] || { echo "display smoke: test program exit code $rc (bits: see tests/display/smoke.c)"; ok=0; }
check() { echo "$log" | grep -qE "$1" || { echo "display smoke: missing log line: $1"; ok=0; }; }
check 'started from DllMain'
check 'InitializeASI called'
check 'hook SetWindowPos: (hot-patched|chained)'
check "CreateWindowExA class 'STATIC' title 'smoke' style 10000000 ex 00000000 at 10,20 size 300x200 .* from test_display.exe\\+"
check 'SetWindowPos [0-9A-F]+ \[Static\] after 00000000 at 30,40 size 320x240 flags 0014 -> 1, from test_display.exe\+'
check 'SetWindowLongA [0-9A-F]+ \[Static\] STYLE = 10C00000'
check 'DestroyWindow [0-9A-F]+ \[Static\] -> 1'
check 'ChangeDisplaySettingsExA [0-9]+x[0-9]+x[0-9]+ [0-9]+ Hz .* flags 2 -> 0, from test_display.exe\+'
check 'hooked vtable test_display.exe\+[0-9A-F]+ \(ddraw v7\)'
check 'display ours \(target [0-9]+x[0-9]+\)'
check 'borderless: Mode=borderless'
check 'fmv: 640x480x16 emulated on [0-9A-F]+; DXWrapper asked for [0-9]+x[0-9]+x16 -> 00000000'
check 'fmv: primary [0-9A-F]+ is [0-9]+x[0-9]+ \(16 bpp\); the video draws into private surface [0-9A-F]+ \(640x480\) shown at'
check 'fmv: Lock of the primary redirected to [0-9A-F]+ -> 00000000 \[size 124 .* 640x480 .* pitch 1280\]'
check 'fmv: bars cleared to black -> 00000000'
check 'fmv: frame 1 presented: Blt 640x480 -> [0-9]+x[0-9]+ at [0-9]+,[0-9]+ -> 00000000 in [0-9]+ us'
check 'fmv: video primary released: 10 video frames presented, 0 failed'
check 'Surface::Flip from test_display.exe\+[0-9A-F]+: 10 \(\+10\)'
check 'd3d9: hooked vtable test_display.exe\+[0-9A-F]+ \(IDirect3D9: CreateDevice\)'
check 'd3d9: hooked vtable test_display.exe\+[0-9A-F]+ \(device: Reset, Present\)'
check 'exe import GDI32.DLL!StretchBlt \(the logo screen\): hooked'
check 'logo: StretchBlt 640x480 -> 640x480 at \(0,0\) redrawn to [0-9]+x[0-9]+ at \([0-9]+,[0-9]+\) in window [0-9A-F]+ \(client [0-9]+x[0-9]+\)'
check 'logo: overlay [0-9A-F]+ over the game window \(-?[0-9]+,-?[0-9]+\)-\(-?[0-9]+,-?[0-9]+\), until the renderer.s first Flip'
check 'logo: now drawn into the game.s own frames \(back buffer, 64x48 at 0,0\)'
check 'logo: overlay closed \(the same logo is in the game.s frames under it\)'
check 'logo: the game.s frames take over \(first drawn frame, pixel FFFFFF at [0-9]+,[0-9]+\): 6 logo frame\(s\)'
check 'logo: our copies of the logo freed \(about [0-9]+ KB\)'
check 'logo shown, released and freed'
check 'borderless: CreateDevice adapter 0 \[[0-9]+x[0-9]+ format 22, 1 back buffer\(s\), swap 1, window [0-9A-F]+, windowed 0, 144 Hz, interval 00000001\]: fullscreen -> windowed on monitor \(-?[0-9]+,-?[0-9]+\)-\(-?[0-9]+,-?[0-9]+\) -> 00000000'
check 'd3d9: CreateDevice adapter 0 type 1 flags 00000040 \[.*windowed 1, 0 Hz.*\] -> 00000000'
check 'borderless: CreateDevice refused the windowed device \(8876086C\): exclusive fullscreen as before'
check 'borderless: Reset of [0-9A-F]+ \[.*windowed 0, 144 Hz.*\]: fullscreen -> windowed on monitor'
check 'below native: the renderer [0-9A-F]+ asks for 1024x768x32 on the [0-9]+x[0-9]+ monitor: passed to DXWrapper at that size'
check 'ChangeDisplaySettingsExA \(no device: the main monitor\) 1024x768x[0-9]+ [0-9]+ Hz flags 6 held: answered done, the monitor stays [0-9]+x[0-9]+, from test_display.exe\+'
check 'below native: SetWindowPos [0-9A-F]+ \[Static\] at 0,0 size 1024x768 kept over the monitor'
check 'below native: device [0-9A-F]+ presents its 1024x768 picture (into|over the whole)'
check 'below native: off \(the renderer [0-9A-F]+ asks for [0-9]+x[0-9]+, the monitor.s size\)'
check 'below native: used; 1 display change\(s\) held, 1 window call\(s\) kept over the monitor, 2 present\(s\)'
check 'monitor now [0-9]+x[0-9]+'
check 'watcher: started'
[ $ok = 1 ] || { echo "--- log ---"; echo "$log"; exit 1; }

# the windowed run (2c): Mode=windowed, a remembered 800x600 picture
win="$out/win"
mkdir -p "$win/SoulbringerModern"
cp "$out/test_display.exe" build/sbm_display.asi "$win/"
printf '[Display]\r\nMode=windowed\r\n[Debug]\r\nDisplayLog=1\r\n[Smoke]\r\nRun=1\r\n' > "$win/SoulbringerModern.ini"
printf '800x600\r\n' > "$win/SoulbringerModern/window_size.txt"
mkdir -p "$win/appdata/GOG/SoulBringer"
printf '[Launcher]\r\nDevice=13\r\nGraphicsMode=24\r\n' > "$win/appdata/GOG/SoulBringer/LauncherConfig.ini"
appdata=$(cd "$win/appdata" && pwd -W 2>/dev/null || pwd)
rc=0; (cd "$win" && APPDATA="$appdata" ./test_display.exe) || rc=$?
log=$(cat "$win"/SoulbringerModern/logs/*_display.log 2>/dev/null || true)
[ $rc -eq 0 ] || { echo "display smoke (windowed): test program exit code $rc (bits: see tests/display/smoke.c)"; ok=0; }
check 'windowed: remembered picture size 800x600'
check 'windowed: the launcher.s choice \(Device 13, GraphicsMode 24\) not seen before: the remembered size until the renderer asks'
check 'windowed: learned: the launcher.s choice \(Device 13, GraphicsMode 24\) is 1024x768'
check 'windowed: Mode=windowed; window .*, client 800x600: the videos are asked at the monitor.s [0-9]+x[0-9]+ and shown 4:3 in that client'
check 'fmv: 640x480x16 emulated on [0-9A-F]+; DXWrapper asked for [0-9]+x[0-9]+x16 -> 00000000'
check 'windowed: SetWindowLong [0-9A-F]+ \[Static\] STYLE 80000000 kept windowed as 00CA0000'
check 'windowed: CreateDevice adapter 0 \[.*windowed 0, 144 Hz.*\]: fullscreen -> windowed in a window at'
check 'windowed: the renderer [0-9A-F]+ asks for 1024x768x32: passed to DXWrapper at that size, the window.s client area follows it \(remembered for the next start: saved\)'
check 'windowed: SetWindowPos [0-9A-F]+ \[Static\] at 0,0 size 1024x768 kept at the window.s place'
check 'windowed: a move of the game window to [0-9]+,[0-9]+ size [0-9]+x[0-9]+ \(flags 0014\) put back at'
check 'windowed: the Windows pointer shown over the window.s frame \(hit test 2; display count raised by 1\)'
check 'windowed: during the player.s drag \(message 0046\) -?[0-9]+,-?[0-9]+,[0-9]+,[0-9]+ was changed to -3,-37,[0-9]+,[0-9]+ by an earlier window procedure: given back'
check 'windowed: the player moved the window to [0-9]+,[0-9]+: kept there'
check 'windowed: window procedure of [0-9A-F]+ wrapped \(the earlier one at .*\): its place is kept'
check 'windowed: picture 1024x768; [0-9]+ display change\(s\) held, 1 window call\(s\) kept at the window.s place, 1 style change\(s\) kept windowed; [0-9]+ hidden move\(s\) put back, 1 drag change\(s\) given back; pointer shown over the frame 1 time\(s\); cursor: .*locked again by 0 click'
grep -q '^1024x768' "$win/SoulbringerModern/window_size.txt" || { echo "display smoke (windowed): window_size.txt not 1024x768"; ok=0; }
grep -q '^13 24 1024x768' "$win/SoulbringerModern/window_modes.txt" || { echo "display smoke (windowed): window_modes.txt has no 13 24 1024x768"; ok=0; }
# the same launcher choice again, with another remembered size: the learned size wins
[ $ok = 1 ] && {
    rm -rf "$win/SoulbringerModern/logs"; printf '800x600\r\n' > "$win/SoulbringerModern/window_size.txt"
    rc=0; (cd "$win" && APPDATA="$appdata" ./test_display.exe) || rc=$?
    log=$(cat "$win"/SoulbringerModern/logs/*_display.log 2>/dev/null || true)
    [ $rc -eq 0 ] || { echo "display smoke (windowed, second start): exit code $rc"; ok=0; }
    check 'windowed: the launcher.s choice \(Device 13, GraphicsMode 24\) is 1024x768 \(learned before\): the window takes that size'
    check 'windowed: Mode=windowed; window .*, client 1024x768'
}
[ $ok = 1 ] || { echo "--- windowed log ---"; echo "$log"; exit 1; }

# the exclusive fullscreen run: Mode=exclusive is DXWrapper's own, the module only logs
exc="$out/exc"
mkdir -p "$exc"
cp "$out/test_display.exe" build/sbm_display.asi "$exc/"
printf '[Display]\r\nMode=Exclusive\r\n[Debug]\r\nDisplayLog=1\r\n[Smoke]\r\nRun=2\r\n' > "$exc/SoulbringerModern.ini"
rc=0; (cd "$exc" && ./test_display.exe) || rc=$?
log=$(cat "$exc"/SoulbringerModern/logs/*_display.log 2>/dev/null || true)
[ $rc -eq 0 ] || { echo "display smoke (exclusive): test program exit code $rc (bits: see tests/display/smoke.c)"; ok=0; }
check 'display DXWrapper.s alone'
check 'exclusive: Mode=exclusive: exclusive fullscreen is DXWrapper.s own; the module changes nothing \(logging only\)'
check 'DD::SetDisplayMode [0-9A-F]+ v[0-9] 640x480x16 0 Hz flags 0 -> 00000000'
if echo "$log" | grep -qE 'fmv: |borderless: Mode|windowed: Mode|held: answered done|made windowed'; then echo "display smoke (exclusive): the module changed something"; ok=0; fi
[ $ok = 1 ] || { echo "--- exclusive log ---"; echo "$log"; exit 1; }

# [Display] Monitor (LAUNCHER_PLAN E5): the test program names the main monitor, which its fake Direct3D 9 calls adapter 1
mon="$out/mon"
mkdir -p "$mon"
cp "$out/test_display.exe" build/sbm_display.asi "$mon/"
printf '[Display]\r\nMode=borderless\r\n[Debug]\r\nDisplayLog=1\r\n[Smoke]\r\nRun=3\r\n' > "$mon/SoulbringerModern.ini"
rc=0; (cd "$mon" && ./test_display.exe) || rc=$?
log=$(cat "$mon"/SoulbringerModern/logs/*_display.log 2>/dev/null || true)
[ $rc -eq 0 ] || { echo "display smoke (monitor, borderless): test program exit code $rc"; ok=0; }
check 'monitor: \[Display\] Monitor=\\\\\.\\DISPLAY[0-9]+: found'
check 'monitor: CreateDevice adapter 0 -> 1 \(\\\\\.\\DISPLAY[0-9]+\)'
check 'borderless: CreateDevice adapter 1 \['
check 'monitor: SetWindowPos [0-9A-F]+ \[Static\] at 5,6 size 700x500 kept over the monitor'
check 'ChangeDisplaySettingsExA \(no device: the main monitor\) [0-9]+x[0-9]+x[0-9]+ [0-9]+ Hz flags 2 held: answered done, the monitor stays [0-9]+x[0-9]+ \(\[Display\] Monitor: no display change in this mode\)'
[ $ok = 1 ] || { echo "--- monitor (borderless) log ---"; echo "$log"; exit 1; }
# exclusive + Monitor, no DisplayLog: only the adapter, nothing logged
mex="$out/monexc"
mkdir -p "$mex"
cp "$out/test_display.exe" build/sbm_display.asi "$mex/"
printf '[Display]\r\nMode=exclusive\r\n[Smoke]\r\nRun=4\r\n' > "$mex/SoulbringerModern.ini"
rc=0; (cd "$mex" && ./test_display.exe) || rc=$?
[ $rc -eq 0 ] || { echo "display smoke (monitor, exclusive): test program exit code $rc (bits: see the g_run == 4 block in tests/display/smoke.c)"; ok=0; }
[ -d "$mex/SoulbringerModern/logs" ] && { echo "display smoke (monitor, exclusive): a log was written"; ok=0; }
[ $ok = 1 ] || exit 1

# language files (LAUNCHER_PLAN 13.6): with DisplayLog=1 the module logs every file opened under ...\lang\ and changes
# nothing, even with [Interface] Subtitles=French (the redirect is the renderer DLL's, subtitles.inc)
sub="$out/sub"
mkdir -p "$sub/data/lang/english" "$sub/data/lang/french"
cp "$out/test_display.exe" build/sbm_display.asi "$sub/"
printf '[Display]\r\nMode=exclusive\r\n[Interface]\r\nSubtitles=French\r\n[Debug]\r\nDisplayLog=1\r\n[Smoke]\r\nRun=5\r\n' > "$sub/SoulbringerModern.ini"
for n in e_obj.uni e_panel.uni e_remap.dat english_wavs_stage1.uni; do printf 'E' > "$sub/data/lang/english/$n"; done
for n in f_obj.uni f_remap.dat french_wavs_stage1.uni; do printf 'F' > "$sub/data/lang/french/$n"; done
rc=0; (cd "$sub" && ./test_display.exe) || rc=$?
[ $rc -eq 0 ] || { echo "display smoke (language files): exit code $rc (a bit set = that file was not the English one)"; ok=0; }
log=$(cat "$sub"/SoulbringerModern/logs/*_display.log 2>/dev/null || true)
check 'hook CreateFileA: (hot-patched|chained|patched)'
check 'lang file: data\\lang\\english\\e_obj.uni $'
check 'lang file: data\\lang\\english\\english_wavs_stage1.uni $'
if echo "$log" | grep -q 'french'; then echo "display smoke (language files): the module opened a French file"; ok=0; fi
[ $ok = 1 ] || { echo "--- language files log ---"; echo "$log"; exit 1; }

# an unknown [Display] Mode: borderless, said in the log
unk="$out/unk"
mkdir -p "$unk"
cp "$out/test_display.exe" build/sbm_display.asi "$unk/"
printf '[Display]\r\nMode=fullscreen\r\n[Debug]\r\nDisplayLog=1\r\n' > "$unk/SoulbringerModern.ini"
rc=0; (cd "$unk" && ./test_display.exe) || rc=$?
log=$(cat "$unk"/SoulbringerModern/logs/*_display.log 2>/dev/null || true)
[ $rc -eq 0 ] || { echo "display smoke (unknown mode): test program exit code $rc"; ok=0; }
check '\[Display\] Mode=fullscreen unknown: borderless'
check 'borderless: Mode=borderless'
if [ $ok = 1 ]; then echo "display smoke: ALL PASSED (borderless by default, windowed, exclusive left to DXWrapper, [Display] Monitor in borderless and exclusive, language files logged, an unknown mode)"; else echo "--- unknown mode log ---"; echo "$log"; exit 1; fi
