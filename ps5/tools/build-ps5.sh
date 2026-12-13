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

# Verify libps5platform.a and radv-local.o were staged by fetch-deps.sh
if [[ ! -f "$SDK/target/lib/libps5platform.a" ]]; then
    echo "Missing $SDK/target/lib/libps5platform.a; run fetch-deps.sh first" >&2
    exit 1
fi

echo "==> Building host native tools (ps5-native-tool, libc-builder)..."
bash "$PS5_DIR/tools/build-native-tools.sh"

echo "==> Rebuilding clean-room libc.prx..."
bash "$PS5_DIR/tools/rebuild-libc.sh"

echo "==> Building PS5 title runtime (ps5-crt.o, libps5runtime.a, stubs)..."
bash "$PS5_DIR/tools/build-runtime.sh"

if [[ ! -f "$PREFIX/lib/radv-local.o" ]]; then
    echo "Missing $PREFIX/lib/radv-local.o; run fetch-deps.sh first" >&2
    exit 1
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
