#!/bin/bash
# Decoder-only helper, pinned WebP v1.6.0. C code, no bundled runtime.
set -euo pipefail
cd "$(dirname "$0")/.."
sysroot="$(realpath "${SYSROOT:-$HOME/.cache/q2/sysroot}")"
work="$PWD/build/webp-q2"
mkdir -p "$work"
sha=4fa21912338357f89e4fd51cf2368325b59e9bd9
if [ ! -d "$work/source/.git" ]; then git init -q "$work/source"; git -C "$work/source" remote add origin https://github.com/webmproject/libwebp.git; fi
git -C "$work/source" fetch --depth=1 origin "$sha"
git -C "$work/source" checkout --detach -q FETCH_HEAD
test "$(git -C "$work/source" rev-parse HEAD)" = "$sha"
resource="$(clang -print-resource-dir)"
flags="--target=mipsel-linux-gnu --sysroot=$sysroot -nostdinc -isystem $resource/include -isystem $sysroot/usr/include/mipsel-linux-gnu -isystem $sysroot/usr/include -march=mips32r2 -mabi=32 -mfp64 -mnan=2008 -mabs=2008 -mabicalls -fPIC -ffunction-sections -fdata-sections"
cmake -S "$work/source" -B "$work/build" -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=mipsel -DCMAKE_C_COMPILER=clang "-DCMAKE_C_FLAGS=$flags" -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY -DCMAKE_BUILD_TYPE=MinSizeRel -DBUILD_SHARED_LIBS=OFF -DWEBP_ENABLE_SIMD=OFF -DWEBP_USE_THREAD=OFF -DWEBP_BUILD_ANIM_UTILS=OFF -DWEBP_BUILD_CWEBP=OFF -DWEBP_BUILD_DWEBP=OFF -DWEBP_BUILD_GIF2WEBP=OFF -DWEBP_BUILD_IMG2WEBP=OFF -DWEBP_BUILD_VWEBP=OFF -DWEBP_BUILD_WEBPINFO=OFF -DWEBP_BUILD_LIBWEBPMUX=OFF -DWEBP_BUILD_WEBPMUX=OFF -DWEBP_BUILD_EXTRAS=OFF -DWEBP_BUILD_TESTS=OFF
cmake --build "$work/build" --target webpdemux --parallel 2
clang $flags -Oz -I"$work/source/src" -c src/webp-decode.c -o "$work/decode.o"
clang $flags -Oz -c src/crt-q2.c -o "$work/crt.o"
mkdir -p dist/.qphotos
ld.lld -m elf32ltsmip -e __start --dynamic-linker /lib/ld-linux-mipsn8.so.1 --image-base=0x400000 -z noexecstack --hash-style=sysv --gc-sections -s -o dist/.qphotos/webp-decode "$work/decode.o" "$work/crt.o" "$work/build/libwebpdemux.a" "$work/build/libwebp.a" "$work/build/libsharpyuv.a" "$sysroot/lib/libm.so.6" "$sysroot/lib/libc.so.6" "$sysroot/lib/libgcc_s.so.1" "$sysroot/lib/ld-linux-mipsn8.so.1"
cp "$work/source/COPYING" dist/.qphotos/LICENSE-webp
cp "$work/source/PATENTS" dist/.qphotos/PATENTS-webp
file dist/.qphotos/webp-decode
