#!/bin/sh
# Builds ksu-load (static) with the Android NDK; mkgsiboot.sh puts it in the
# boot ramdisk. On an aarch64 Alpine (Nura): CC="gcc -static" sh build.sh
# usage: NDK=<android-ndk dir> sh build.sh
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
CC=${CC:-"$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android33-clang -static"}
$CC -O2 -Wall -Wextra -s -o "$HERE/ksu-load" "$HERE/ksu-load.c"
echo "built ksu-load"
