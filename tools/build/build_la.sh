#!/bin/sh
# Build In-App/LimitAdjustment -> In-App/LimitAdjustment/bin/libLimitAdjustment.so (arm64)
# Butuh: clang + lld (host Linux atau Termux). Jalankan build_stubs.sh sekali dulu.
set -e; cd "$(dirname "$0")"
SRC=../../In-App/LimitAdjustment
clang++ --target=aarch64-linux-android24 -std=c++17 -O2 -fPIC -shared -Wall -fvisibility=hidden -fno-exceptions -fno-rtti -fno-threadsafe-statics \
  -nostdlib -nostdlibinc -ffreestanding -fuse-ld=lld -Iinc -include b.h -Wl,-soname,libLimitAdjustment.so -Wl,-z,nodelete \
  -Wl,-z,max-page-size=16384 -Wl,--no-undefined -Wl,-s $SRC/src/*.cpp -Lstub -lc -lm -llog -ldl -o $SRC/bin/libLimitAdjustment.so
llvm-readelf -d $SRC/bin/libLimitAdjustment.so | grep -q NODELETE
echo OK $SRC/bin/libLimitAdjustment.so
