#!/data/data/com.termux/files/usr/bin/bash
# Build IrisDX (libIrisDX.so) di Termux, arm64.
# Butuh: pkg install clang
# Header AML (folder "mod" dari AndroidModLoader, MIT, RusJJ) sudah ikut di jni/include/mod/.
set -e
cd "$(dirname "$0")"
INC=jni/include
OUT=libIrisDX.so

[ -f "$INC/mod/amlmod.h" ] || { echo "ERROR: $INC/mod/amlmod.h tidak ada (ekstrak ulang IrisDX.zip utuh)"; exit 1; }
[ -f "$INC/mod/logger.cpp" ] || { echo "ERROR: $INC/mod/logger.cpp tidak ada"; exit 1; }

# ---- shader tertanam: shader/ -> jni/core/shader_embedded.cpp (tanpa python3: file dari paket dipakai)
if command -v python3 >/dev/null 2>&1; then
  python3 tools/embed_shaders.py
else
  echo "  (python3 tidak ada: jni/core/shader_embedded.cpp dari paket dipakai; pkg install python untuk menanam shader/ yang diubah)"
fi

# semua source di jni/ kecuali header AML (logger.cpp AML ditambahkan terpisah)
SRC=$(find jni -name '*.cpp' -not -path 'jni/include/*' | sort)

echo "  CXX libIrisDX ($(echo "$SRC" | wc -l) file)"
clang++ -std=c++17 -O2 -fPIC -shared -DNDEBUG \
  -fno-exceptions -fno-rtti -fvisibility=hidden -nostdlib++ \
  -Ijni -I"$INC" \
  $SRC "$INC/mod/logger.cpp" \
  -llog -ldl -lm \
  -Wl,--no-undefined -Wl,--gc-sections -Wl,-soname,$OUT \
  -o $OUT
# salinan dengan simbol: kirim bersama aml_crashlog.txt kalau crash, supaya alamat bisa dipetakan ke fungsi
cp $OUT libIrisDX.debug.so
llvm-strip --strip-unneeded $OUT 2>/dev/null || true
echo "OK -> $OUT (simbol: libIrisDX.debug.so, tidak perlu dipasang)"
