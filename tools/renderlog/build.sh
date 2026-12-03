#!/bin/sh
# Build the renderer logging proxy twice: build/renderlog/D3d6Lib.dll and build/renderlog/D3d7Lib.dll.
# Same toolchain as the main DLL (clang, lld-link, llvm-dlltool, python3 or $PYTHON); no C runtime.
set -e
cd "$(dirname "$0")/../.."
out=build/renderlog
mkdir -p "$out"
llvm-dlltool -m i386 -k -d tools/renderlog/kernel32.def -l "$out/kernel32.lib"
llvm-dlltool -m i386 -k -d tools/renderlog/user32.def   -l "$out/user32.lib"
for lib in D3d6Lib D3d7Lib; do
  if [ "$lib" = D3d6Lib ]; then ex=tools/renderlog/exports_d3d6.txt; else ex=src/exports.txt; fi
  "${PYTHON:-python3}" tools/renderlog/gen.py "$ex" "$lib" "$out/$lib"
  clang -target i686-pc-windows-msvc -O2 -ffreestanding -fno-builtin -fno-stack-protector -mno-stack-arg-probe \
        -mno-sse -mno-mmx -march=i686 -Wall -I"$out/$lib" -c tools/renderlog/renderlog.c -o "$out/$lib/renderlog.obj"
  lld-link -dll -nodefaultlib -entry:DllMain -machine:x86 -safeseh:no -dynamicbase -subsystem:windows \
        -def:"$out/$lib/renderlog.def" -out:"$out/$lib.dll" "$out/$lib/renderlog.obj" "$out/kernel32.lib" "$out/user32.lib"
  echo "built $out/$lib.dll"
done
# smoke test exe (tools/renderlog/README.md, "Build")
printf 'LIBRARY KERNEL32.dll\nEXPORTS\nLoadLibraryA@4\nFreeLibrary@4\nGetProcAddress@8\nAddVectoredExceptionHandler@8\nExitProcess@4\n' > "$out/k32test.def"
llvm-dlltool -m i386 -k -d "$out/k32test.def" -l "$out/k32test.lib"
clang -target i686-pc-windows-msvc -O1 -ffreestanding -fno-builtin -fno-stack-protector -mno-stack-arg-probe \
      -c tools/renderlog/test_renderlog.c -o "$out/test_renderlog.obj"
lld-link -nodefaultlib -entry:start -machine:x86 -safeseh:no -subsystem:console -out:"$out/test_renderlog.exe" \
      "$out/test_renderlog.obj" "$out/k32test.lib"
echo "built $out/test_renderlog.exe"
# argument-check test: a fake renderer and a driver (tools/renderlog/test_checks.c)
clang -target i686-pc-windows-msvc -O1 -ffreestanding -fno-builtin -fno-stack-protector -mno-stack-arg-probe -DFAKE \
      -c tools/renderlog/test_checks.c -o "$out/fake_renderer.obj"
lld-link -dll -nodefaultlib -entry:DllMain -machine:x86 -safeseh:no -subsystem:windows -out:"$out/fake_renderer.dll" "$out/fake_renderer.obj"
clang -target i686-pc-windows-msvc -O1 -ffreestanding -fno-builtin -fno-stack-protector -mno-stack-arg-probe \
      -c tools/renderlog/test_checks.c -o "$out/test_checks.obj"
lld-link -nodefaultlib -entry:start -machine:x86 -safeseh:no -subsystem:console -out:"$out/test_checks.exe" \
      "$out/test_checks.obj" "$out/k32test.lib"
echo "built $out/test_checks.exe"
if [ "$1" = test ]; then
  t="$out/checktest"; rm -rf "$t"; mkdir -p "$t"
  cp "$out/D3d7Lib.dll" "$out/fake_renderer.dll" "$out/test_checks.exe" "$t/"
  printf '[D3d7Lib]\r\nTarget=fake_renderer.dll\r\n' > "$t/RenderLog.ini"
  (cd "$t" && timeout 30 ./test_checks.exe) || { echo "TEST FAILED: test_checks.exe exit $?"; exit 1; }
  got=$(sed -n '/^argument checks/,/^$/p' "$t"/RenderLog_D3d7Lib_test_checks_*.log | grep -E '^  [a-z]' | grep -vE ' from ' | awk '{print $NF}' | tr '\n' ' ')
  want="1 1 1 1 2 1 1 "
  if [ "$got" = "$want" ]; then echo "argument checks: ALL PASSED ($got)"; else echo "argument checks: FAILED, got '$got', want '$want'"; cat "$t"/RenderLog_*.log; exit 1; fi
fi
# AI node-table watch test (tools/renderlog/test_watch.c)
printf 'LIBRARY KERNEL32.dll\nEXPORTS\nLoadLibraryA@4\nFreeLibrary@4\nGetProcAddress@8\nGetModuleHandleA@4\nWritePrivateProfileStringA@16\nExitProcess@4\n' > "$out/k32watch.def"
llvm-dlltool -m i386 -k -d "$out/k32watch.def" -l "$out/k32watch.lib"
clang -target i686-pc-windows-msvc -O1 -ffreestanding -fno-builtin -fno-stack-protector -mno-stack-arg-probe \
      -c tools/renderlog/test_watch.c -o "$out/test_watch.obj"
lld-link -nodefaultlib -entry:start -machine:x86 -safeseh:no -subsystem:console -out:"$out/test_watch.exe" \
      "$out/test_watch.obj" "$out/k32watch.lib"
echo "built $out/test_watch.exe"
if [ "$1" = test ]; then
  t="$out/watchtest"; rm -rf "$t"; mkdir -p "$t"
  cp "$out/D3d7Lib.dll" "$out/fake_renderer.dll" "$out/test_watch.exe" "$t/"
  (cd "$t" && timeout 30 ./test_watch.exe); rc=$?
  log=$(cat "$t"/RenderLog_D3d7Lib_test_watch_*.log 2>/dev/null)
  ok=1
  [ $rc -eq 0 ] || { echo "watch: exit code $rc (a watchpoint fired after unload, or the logger failed)"; ok=0; }
  echo "$log" | grep -q "WATCH: BAD VALUE 00000080 written to node table slot 3" || { echo "watch: bad write not caught"; ok=0; }
  echo "$log" | grep -q "by the instruction before .* = test_watch.exe+" || { echo "watch: writer not named"; ok=0; }
  echo "$log" | grep -q "WATCH: new writer .* wrote .* to slot 5" || { echo "watch: good write to slot 5 not listed"; ok=0; }
  echo "$log" | grep -q "AI TABLE: entry 3 = 00000080" || { echo "watch: table check did not report entry 3"; ok=0; }
  if [ $ok = 1 ]; then echo "ai watch: ALL PASSED"; else echo "ai watch: FAILED"; echo "$log"; exit 1; fi
fi
