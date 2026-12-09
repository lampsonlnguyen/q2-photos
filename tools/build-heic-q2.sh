#!/bin/bash
# Experimental HEIC-only codec build. No C++ or codec linked into main gallery.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"
sysroot="$(realpath "${Q2_SYSROOT:-$HOME/.cache/q2/sysroot}")"
work="$root/build/heic-q2"
prefix="$work/prefix"
mkdir -p "$work" "$prefix"
# Exact source revisions from upstream release tags v1.23.7 / v1.1.3.
clone() {
  local url=$1 dest=$2 sha=$3
  if [ ! -d "$dest/.git" ]; then git init -q "$dest"; git -C "$dest" remote add origin "$url"; fi
  git -C "$dest" fetch --depth=1 origin "$sha"
  git -C "$dest" checkout --detach -q FETCH_HEAD
  test "$(git -C "$dest" rev-parse HEAD)" = "$sha"
}
clone https://github.com/strukturag/libde265.git "$work/de265" ba62bf4cfb3242f3bf0a45617ff09e35236e4d82
clone https://github.com/strukturag/libheif.git "$work/heif" 12a259a5882dd99d45ec5fc77e296a3b620d1e2e
for l in libc.so.6 libgcc_s.so.1 libstdc++.so.6 libpthread.so.0 libm.so.6 libdl.so.2 librt.so.1 ld-linux-mipsn8.so.1; do test -f "$sysroot/lib/$l"; done
gccver=$(mipsel-linux-gnu-g++ -dumpversion)
cpp="/usr/mipsel-linux-gnu/include/c++/$gccver"
test -d "$cpp"
mkdir -p "$work/headers/gnu"
cp /usr/mipsel-linux-gnu/include/gnu/stubs-o32_hard.h "$work/headers/gnu/stubs-o32_hard_2008.h"
# Use a single coherent set of cross libc headers, as q2-books does.
flags="--target=mipsel-linux-gnu -march=mips32r2 -mabi=32 -mfp64 -mnan=2008 -mabs=2008 -mabicalls -fPIC -ffunction-sections -fdata-sections -D_GLIBCXX_USE_CXX11_ABI=0 -isystem $work/headers -isystem /usr/mipsel-linux-gnu/include"
cppflags="$flags -isystem $cpp -isystem $cpp/mipsel-linux-gnu -isystem $cpp/backward"
cm=( -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=mipsel -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ "-DCMAKE_C_FLAGS=$flags" "-DCMAKE_CXX_FLAGS=$cppflags" -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY -DCMAKE_BUILD_TYPE=MinSizeRel "-DCMAKE_INSTALL_PREFIX=$prefix" -DCMAKE_INSTALL_LIBDIR=lib -DBUILD_SHARED_LIBS=OFF -DTHREADS_PREFER_PTHREAD_FLAG=ON )
cmake -S "$work/de265" -B "$work/de265-build" "${cm[@]}" -DENABLE_SDL=OFF -DENABLE_SIMD=OFF -DENABLE_DECODER=OFF -DENABLE_ENCODER=OFF
cmake --build "$work/de265-build" --parallel 2
cmake --install "$work/de265-build"
cmake -S "$work/heif" -B "$work/heif-build" "${cm[@]}" \
 -DBUILD_TESTING=OFF -DWITH_EXAMPLES=OFF -DBUILD_DOCUMENTATION=OFF -DWITH_GDK_PIXBUF=OFF \
 -DENABLE_PLUGIN_LOADING=OFF -DENABLE_PARALLEL_TILE_DECODING=OFF \
 -DWITH_LIBDE265=ON "-DLIBDE265_INCLUDE_DIR=$prefix/include" "-DLIBDE265_LIBRARY=$prefix/lib/libde265.a" \
 -DWITH_X265=OFF -DWITH_X264=OFF -DWITH_OpenH264_DECODER=OFF \
 -DWITH_AOM_DECODER=OFF -DWITH_AOM_ENCODER=OFF -DWITH_DAV1D=OFF \
 -DWITH_LIBSHARPYUV=OFF -DWITH_HEADER_COMPRESSION=OFF
cmake --build "$work/heif-build" --parallel 2
cmake --install "$work/heif-build"
clang $flags -Oz -std=gnu11 -I"$prefix/include" -c src/heif-first.c -o "$work/first.o"
clang --target=mipsel-linux-gnu --sysroot="$sysroot" -isystem "$sysroot/usr/include/mipsel-linux-gnu" -march=mips32r2 -mabi=32 -mfp64 -mnan=2008 -mabs=2008 -mabicalls -fPIC -Oz -c src/crt-heic.c -o "$work/crt.o"
clang $flags -Oz -c src/heic-compat.c -o "$work/compat.o"
mkdir -p dist/.qphotos
ld.lld -m elf32ltsmip -e __start --dynamic-linker /lib/ld-linux-mipsn8.so.1 --image-base=0x400000 -z noexecstack --hash-style=sysv --gc-sections -s \
 -o dist/.qphotos/heif-first "$work/first.o" "$work/crt.o" "$work/compat.o" --start-group "$prefix/lib/libheif.a" "$prefix/lib/libde265.a" --end-group \
 "$sysroot/lib/libstdc++.so.6" "$sysroot/lib/libm.so.6" "$sysroot/lib/libpthread.so.0" "$sysroot/lib/libdl.so.2" "$sysroot/lib/librt.so.1" \
 "$sysroot/lib/libc.so.6" "$sysroot/lib/libgcc_s.so.1" "$sysroot/lib/ld-linux-mipsn8.so.1"
file dist/.qphotos/heif-first
mipsel-linux-gnu-readelf -h -d -V dist/.qphotos/heif-first
ls -lh dist/.qphotos/heif-first
