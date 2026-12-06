#!/bin/sh
# Build the Boehm GC as one static library for a release of plain: tools/build_gc.sh SOURCE OUT [C compiler...]
# SOURCE is an unpacked bdwgc release (gc-8.2.8); OUT gets include/ and lib/libgc.a. The whole collector is
# compiled as one file (extra/gc.c) with the options its own configure picks for threads, so no build system is
# needed, only a C compiler (the release uses Zig's: tools/build_gc.sh gc-8.2.8 out zig cc).
set -eu
src="$1"
out="$2"
shift 2
[ "$#" -gt 0 ] || set -- cc
mkdir -p "$out/lib" "$out/include"
"$@" -c -O2 -fPIC -I "$src/include" \
  -DGC_THREADS -DPARALLEL_MARK -DTHREAD_LOCAL_ALLOC -D_REENTRANT -DHANDLE_FORK \
  -DGC_BUILTIN_ATOMIC -DNO_EXECUTE_PERMISSION -DALL_INTERIOR_POINTERS -DENABLE_DISCLAIM \
  -DGC_ATOMIC_UNCOLLECTABLE -DGC_GCJ_SUPPORT -DJAVA_FINALIZATION -DUSE_MMAP -DUSE_MUNMAP -DNDEBUG \
  -Wno-unused-command-line-argument \
  "$src/extra/gc.c" -o "$out/lib/gc.o"
rm -f "$out/lib/libgc.a"
ar rcs "$out/lib/libgc.a" "$out/lib/gc.o"
rm "$out/lib/gc.o"
cp "$src/include/"*.h "$out/include/"
cp "$src/README.md" "$out/README.md" # its licence is at the end
