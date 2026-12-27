#!/bin/sh
# Build libSAUI.so (arm64) dengan NDK r26 ke atas: NDK=/path/android-ndk sh build.sh
# Termux: CXX=clang++ sh build.sh
# Flag nodelete wajib: hook menunjuk ke kode library ini.
set -e
cd "$(dirname "$0")"
OUT=${OUT:-bin/libSAUI.so}
mkdir -p "$(dirname "$OUT")"
[ -n "$CXX" ] || CXX="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android24-clang++"
$CXX -std=c++17 -O2 -fPIC -shared -fvisibility=hidden -ffunction-sections -fdata-sections -fno-exceptions -fno-rtti -fno-threadsafe-statics \
  -Wall -Wextra -Wno-unused-parameter -nostdlib++ \
  -Wl,--gc-sections -Wl,-soname,libSAUI.so -Wl,-z,defs -Wl,-z,nodelete -Wl,-z,max-page-size=16384 -Wl,-s \
  src/base.cpp src/gfx.cpp src/menu.cpp src/settings.cpp src/hub.cpp src/mods.cpp src/popup.cpp src/loading.cpp src/sautils.cpp src/hud.cpp \
  -llog -ldl -lm -o "$OUT"
