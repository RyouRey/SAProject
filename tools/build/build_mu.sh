#!/bin/sh
# Build In-App/ModernUI (arm64). Flag NODELETE wajib: hook menunjuk ke kode library ini.
#   sh build_mu.sh          -> bin/libModernUI.so      (versi tanam di APK: tanpa log, tanpa .ini)
#   sh build_mu.sh aml      -> bin/libModernUI-aml.so  (versi folder mods AML: dengan log dan .ini)
set -e; cd "$(dirname "$0")"
SRC=../../In-App/ModernUI
if [ "$1" = aml ]; then FLAGS=; OUT=$SRC/bin/libModernUI-aml.so; else FLAGS=-DMU_EMBED; OUT=$SRC/bin/libModernUI.so; fi
clang++ $FLAGS --target=aarch64-linux-android24 -std=c++17 -O2 -fPIC -shared -fvisibility=hidden -ffunction-sections -fdata-sections \
  -Wall -Wextra -Wno-unused-parameter -nostdlib -nostdlibinc -ffreestanding -fno-exceptions -fno-rtti -fno-threadsafe-statics \
  -fuse-ld=lld -Iinc -include b.h -Wl,--gc-sections -Wl,-soname,libModernUI.so -Wl,-z,defs -Wl,-z,nodelete -Wl,-z,max-page-size=16384 -Wl,-s \
  $SRC/src/base.cpp $SRC/src/gfx.cpp $SRC/src/menu.cpp $SRC/src/settings.cpp $SRC/src/hub.cpp $SRC/src/mods.cpp $SRC/src/sautils.cpp $SRC/src/popup.cpp $SRC/src/loading.cpp \
  -Lstub -lc -lm -lz -llog -ldl -o $OUT
llvm-readelf -d $OUT | grep -q NODELETE
echo OK $OUT
