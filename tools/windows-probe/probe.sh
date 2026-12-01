#!/bin/sh
# Build small programs for Windows, from plain C up to a Plain program, to find where Windows programs break.
# Usage: PLAIN_WINDOWS_GC=... sh tools/windows-probe/probe.sh OUT
set -u
out=$1
mkdir -p "$out"
here=$(dirname "$0")
root=$(cd "$here/../.." && pwd)
gc=$PLAIN_WINDOWS_GC
cc() { clang --target=x86_64-w64-mingw32 -D__USE_MINGW_ANSI_STDIO=1 -O2 -I "$gc/include" -I "$root/runtime" "$@"; }
cc "$here/t1_hello.c" -static -o "$out/t1_hello.exe" && echo built t1
cc "$here/t2_gc.c" -L "$gc/lib" -static -lgc -lpthread -o "$out/t2_gc.exe" && echo built t2
cc "$here/t3_tls.c" -static -o "$out/t3_tls.exe" && echo built t3
objs=""
for f in core text list map files json crypto pattern time jsonpath; do
  cc -c "$root/runtime/$f.c" -o "$out/$f.o" && objs="$objs $out/$f.o"
done
cc "$here/t4_runtime.c" $objs -L "$gc/lib" -static -lgc -lbcrypt -lpthread -lm -o "$out/t4_runtime.exe" && echo built t4
echo 'say "t5 plain".' > "$out/t5.eng"
"$root/compiler-rs/target/release/plain" build "$out/t5.eng" -o "$out/t5_plain.exe" --target windows && echo built t5
"$root/compiler-rs/target/release/plain" ir "$out/t5.eng" > "$out/t5.ll"
ls -la "$out"
