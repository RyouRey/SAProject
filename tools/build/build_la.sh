#!/bin/sh
# Build In-App/LimitAdjustment -> In-App/LimitAdjustment/bin/libLimitAdjustment.so (arm64)
# Sejak v0.25 butuh header Android lengkap: Termux (clang, lld) atau NDK lewat NDKBIN=$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin
set -e; exec sh "$(dirname "$0")/../../In-App/LimitAdjustment/build.sh"
