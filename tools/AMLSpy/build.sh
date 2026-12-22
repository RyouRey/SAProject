#!/bin/sh
# Pakai: CC=<ndk>/clang sh build.sh
: "${CC:=clang}"
"$CC" --target=aarch64-linux-android24 -O2 -fPIC -shared -fvisibility=hidden -fuse-ld=lld \
  -Wl,-soname,libAMLSpy.so -Wl,-z,max-page-size=16384 -Wl,--no-undefined -Wl,-s \
  -o libAMLSpy.so src/amlspy.c -llog -ldl && echo "Jadi: $(pwd)/libAMLSpy.so"
