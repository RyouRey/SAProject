#!/bin/sh
# Buat stub libc/libm/libz/liblog/libdl (hanya untuk link; di HP yang dipakai library asli Android)
set -e; cd "$(dirname "$0")"
for l in c m z log dl; do
  clang -w --target=aarch64-linux-android24 -shared -nostdlib -fuse-ld=lld stub/lib$l.c -o stub/lib$l.so -Wl,-soname,lib$l.so
done
echo OK
