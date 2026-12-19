#!/data/data/com.termux/files/usr/bin/sh
# Compile di Termux: pkg install clang lld && sh build.sh
set -e
cd "$(dirname "$0")"
clang++ --target=aarch64-linux-android24 -std=c++17 -O2 -fPIC -shared -Wall \
  -fvisibility=hidden -fno-exceptions -fno-rtti -fno-threadsafe-statics \
  -nostdlib++ -fuse-ld=lld -Wl,-soname,libSALimiter.so -Wl,-z,nodelete \
  -Wl,-z,max-page-size=16384 -Wl,--no-undefined -Wl,-s \
  src/*.cpp -o libSALimiter.so -llog -ldl
echo "Jadi: $(pwd)/libSALimiter.so"
