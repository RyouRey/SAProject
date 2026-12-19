#!/bin/sh
# Menyiapkan lab: GTA SA dari source decompile (github.com/Almamu/gtasa-android-matching),
# dijalankan di Linux x86 (Ubuntu 24.04) tanpa GPU, render software Mesa di layar virtual Xvfb.
# Pakai: sh setup.sh /path/ke/GTA_SA_2_10.apk /path/ke/main.8.*.obb /path/ke/patch.8.*.obb
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
WORK=${LAB_DIR:-$HOME/salab}
APK=$1; MAIN=$2; PATCH=$3
mkdir -p "$WORK" && cd "$WORK"

# 1. paket 32-bit (pustaka runtime) + alat
dpkg --add-architecture i386; apt-get update -qq
apt-get install -y -qq gcc-multilib g++-multilib ninja-build cmake clang xvfb xdotool imagemagick gdb \
  libegl-mesa0:i386 libgl1-mesa-dri:i386 libgles2:i386 libegl1:i386 libgl1:i386 libglx-mesa0:i386 \
  libopenal1:i386 libsdl2-2.0-0:i386
# header dev 32-bit diambil tanpa install (bentrok dengan versi amd64)
mkdir -p x86dev/debs && (cd x86dev/debs && apt-get download libsdl2-dev:i386 libgles-dev:i386 libopenal-dev:i386 \
  libegl-dev:i386 libgl-dev:i386 libglvnd-core-dev:i386 && for d in *.deb; do dpkg -x $d ../root; done)
(cd x86dev/root/usr/lib/i386-linux-gnu && for l in *.so; do t=$(readlink $l); [ -e "$t" ] || ln -sf /usr/lib/i386-linux-gnu/$(basename $t) $(basename $t); done)

# 2. source decompile + patch port (patch bawaan port sudah tidak cocok dengan source terbaru; C++14 untuk clang baru)
[ -d gtasa-android-matching ] || git clone --filter=blob:limit=2m https://github.com/Almamu/gtasa-android-matching.git
cd gtasa-android-matching
git checkout -q 3522df15 && git apply "$HERE/patches/port-linux-head.patch"
export PKG_CONFIG_LIBDIR=$WORK/x86dev/root/usr/lib/i386-linux-gnu/pkgconfig PKG_CONFIG_SYSROOT_DIR=$WORK/x86dev/root
INC=-I$WORK/x86dev/root/usr/include/i386-linux-gnu
CC=clang CXX=clang++ cmake -S port/linux -B build/linux -G Ninja -DCMAKE_CXX_FLAGS="$INC" -DCMAKE_C_FLAGS="$INC"
ninja -C build/linux -j"$(nproc)"
cd "$WORK"

# 3. data game: assets dari APK, OBB apa adanya
mkdir -p gamedata user
unzip -qo "$APK" 'assets/*' -d gamedata
ln -sf "$(realpath "$MAIN")" gamedata/main.obb
ln -sf "$(realpath "$PATCH")" gamedata/patch.obb
echo "Lab siap di $WORK. Jalankan: sh $HERE/run.sh"
