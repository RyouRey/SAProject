#!/data/data/com.termux/files/usr/bin/bash
# Build CheatMenu di Termux (HP arm64).
# Sekali di awal:  pkg install -y clang binutils
# Header AML (AndroidModLoader/mod) dan SAUtils sudah ikut di paket: tidak perlu git/clone.
# Tanpa SAUtils (tombol melayang sendiri saja):  NOSAUTILS=1 bash build.sh
set -e
cd "$(dirname "$0")"

# Header AML ikut di paket: AndroidModLoader/mod (RusJJ/AndroidModLoader, MIT, AndroidModLoader/LICENSE)
HDIR=AndroidModLoader/mod
if [ ! -f "$HDIR/amlmod.h" ]; then echo "$HDIR/amlmod.h tidak ada: ekstrak ulang CheatMenu-v1.4.1.zip"; exit 1; fi

# Header SAUtils (isautils.h) untuk widget
EXTRA=""
if [ -z "$NOSAUTILS" ]; then
  if [ -f SAUtils/isautils.h ]; then EXTRA="-I SAUtils"; echo "SAUtils: isautils.h dipakai";
  else echo "SAUtils: isautils.h tidak ada, dibangun tanpa widget SAUtils"; fi
else
  EXTRA="-DCM_NO_SAUTILS"; echo "SAUtils: dimatikan (NOSAUTILS=1)"
fi

# -nostdlib++ : jangan link libc++ milik Termux (game tidak bisa memuatnya)
clang++ -shared -fPIC -O2 -std=c++17 -fno-exceptions -fno-rtti -nostdlib++ \
  -I "$HDIR" -I "$(dirname "$HDIR")" $EXTRA \
  main.cpp ui.cpp teleport.cpp extra.cpp scm.cpp shaderlink.cpp -llog -ldl -o libCheatMenu.so

echo "== Library yang dibutuhkan (harus cuma liblog/libc/libm/libdl, TANPA libc++_shared) =="
llvm-readelf -d libCheatMenu.so | grep NEEDED || true
echo "Selesai: $(pwd)/libCheatMenu.so"
