#!/data/data/com.termux/files/usr/bin/sh
# Compile di Termux: pkg install clang lld && sh build.sh
# Di PC dengan NDK: NDKBIN=$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin sh build.sh
set -e
cd "$(dirname "$0")"
B="${NDKBIN:+$NDKBIN/}"
T="--target=aarch64-linux-android24 -O2 -fPIC -Wall -fvisibility=hidden"
O="${TMPDIR:-/tmp}/la-fix.o"
"${B}clang" $T -c src/fix/fix.c -o "$O"
"${B}clang++" $T -std=c++17 -shared -fno-exceptions -fno-rtti -fno-threadsafe-statics \
  -nostdlib++ -fuse-ld=lld -Wl,-soname,libLimitAdjustment.so -Wl,-z,nodelete \
  -Wl,-z,max-page-size=16384 -Wl,--no-undefined -Wl,-s \
  src/*.cpp "$O" -o bin/libLimitAdjustment.so -llog -ldl -lm -lmediandk -landroid
rm -f "$O"
echo "Jadi: $(pwd)/bin/libLimitAdjustment.so"
