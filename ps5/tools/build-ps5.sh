#!/usr/bin/env bash
set -euo pipefail

PS5_DIR=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
DEPS="$PS5_DIR/.deps"
SRC="$DEPS/src"
PREFIX="$DEPS/ps5"
SDK="${PS5_PAYLOAD_SDK:-$DEPS/ps5-payload-sdk}"
SDL_DIR="$SRC/SDL-ee4c47dc0d617b3bc8f35108f9956baf228a1322"

export PS5_PAYLOAD_SDK="$SDK"

# Ensure wasm-rt.h is in build/gen/ so PS5 cross-compile never includes host /usr/include
cp -f /usr/include/wasm-rt.h "$PS5_DIR/build/gen/wasm-rt.h"

# Ensure zlib source is available for build-native-tools.sh if not yet fetched
if [[ ! -f "$SRC/zlib/zlib.h" ]]; then
    echo "Missing $SRC/zlib; run fetch-deps or clone zlib v1.3.1 first" >&2
    exit 1
fi

# Ensure libps5platform.a is built into $SDK/target/lib/
if [[ ! -f "$SDK/target/lib/libps5platform.a" ]]; then
    echo "==> Building libps5platform.a from sdk-git/platform..."
    PLAT_SRC="$SRC/sdk-git/platform"
    PLAT_OBJ="$PS5_DIR/build/ps5platform"
    mkdir -p "$PLAT_OBJ/regex" "$PLAT_OBJ/dlmalloc"
    PLAT_CFLAGS=(-target x86_64-sie-ps5 -fPIC -fno-plt -fno-stack-protector -femulated-tls
        -fvisibility-nodllstorageclass=default -isystem "$SRC/sdk-git/include/freebsd"
        -I"$PLAT_SRC/include" -std=c11 -O2 -w)
    PLAT_OBJS=()
    for f in "$PLAT_SRC"/src/*.c; do
        o="$PLAT_OBJ/$(basename "$f" .c).o"
        clang-18 "${PLAT_CFLAGS[@]}" -c "$f" -o "$o"
        PLAT_OBJS+=("$o")
    done
    for f in "$PLAT_SRC"/src/regex/*.c; do
        o="$PLAT_OBJ/regex/$(basename "$f" .c).o"
        clang-18 "${PLAT_CFLAGS[@]}" -c "$f" -o "$o"
        PLAT_OBJS+=("$o")
    done
    clang-18 "${PLAT_CFLAGS[@]}" -c "$PLAT_SRC/src/dlmalloc/mspace.c" -o "$PLAT_OBJ/dlmalloc/mspace.o"
    PLAT_OBJS+=("$PLAT_OBJ/dlmalloc/mspace.o")
    llvm-ar-18 rcs "$SDK/target/lib/libps5platform.a" "${PLAT_OBJS[@]}"
    cp -a "$PLAT_SRC/include/ps5platform" "$SDK/target/include/"
fi

echo "==> Building host native tools (ps5-native-tool, libc-builder)..."
bash "$PS5_DIR/tools/build-native-tools.sh"

echo "==> Rebuilding clean-room libc.prx..."
bash "$PS5_DIR/tools/rebuild-libc.sh"

echo "==> Building PS5 title runtime (ps5-crt.o, libps5runtime.a, stubs)..."
bash "$PS5_DIR/tools/build-runtime.sh"

if [[ ! -f "$PREFIX/lib/radv-local.o" ]]; then
    echo "==> Building RADV Vulkan driver (radv-local.o)..."
    bash "$PS5_DIR/tools/build-radv.sh"
fi

COMMON=(-G Ninja "-DCMAKE_TOOLCHAIN_FILE=$PS5_DIR/cmake/ps5.cmake" -DCMAKE_BUILD_TYPE=Release)

echo "==> Cross-compiling SDL2 for PS5..."
if [[ ! -f "$PS5_DIR/build/sdl-ps5/build.ninja" ]]; then
    cmake -S "$SDL_DIR" -B "$PS5_DIR/build/sdl-ps5" "${COMMON[@]}" \
        "-DCMAKE_INSTALL_PREFIX=$PREFIX" \
        -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST=OFF \
        -DSDL_OPENGL=OFF -DSDL_VULKAN=OFF -DSDL_LIBSAMPLERATE=OFF -DSDL_LOADSO=OFF
fi
cmake --build "$PS5_DIR/build/sdl-ps5" --target install

echo "==> Cross-compiling Claw2 for PS5..."
if [[ ! -f "$PS5_DIR/build/ps5/build.ninja" ]]; then
    cmake -S "$PS5_DIR" -B "$PS5_DIR/build/ps5" "${COMMON[@]}"
fi
cmake --build "$PS5_DIR/build/ps5" --target claw2-ps5

echo "==> Built PS5 binary: $PS5_DIR/build/ps5/claw2-ps5"
