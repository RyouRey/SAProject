#!/data/data/com.termux/files/usr/bin/sh
# Compile di Termux: pkg install clang lld && sh build.sh
# (atau di PC dengan NDK: CC=$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/clang sh build.sh)
set -e
cd "$(dirname "$0")"
${CC:-clang} --target=aarch64-linux-android24 -O2 -fPIC -shared -Wall \
  -fvisibility=hidden -fuse-ld=lld -Wl,-soname,libFixPatch.so -Wl,-z,nodelete \
  -Wl,-z,max-page-size=16384 -Wl,--no-undefined -Wl,-s \
  src/fixpatch.c -o libFixPatch.so -llog -ldl -lm -lmediandk -landroid
echo "Jadi: $(pwd)/libFixPatch.so"
