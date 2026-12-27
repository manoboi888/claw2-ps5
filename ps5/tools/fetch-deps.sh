#!/usr/bin/env bash
set -euo pipefail

PS5_DIR=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
DEPS="$PS5_DIR/.deps"
SRC="$DEPS/src"
CACHE="$DEPS/cache"
PREFIX="$DEPS/ps5"
SDK_DIR="$DEPS/ps5-payload-sdk"
NATIVE_DIR="$PS5_DIR/native"

mkdir -p "$DEPS" "$SRC" "$CACHE" "$PREFIX/lib" "$PREFIX/include" "$NATIVE_DIR"

verify_sha256() {
    local expected=$1 file=$2
    python3 -c "import hashlib,sys; actual=hashlib.sha256(open(sys.argv[2],'rb').read()).hexdigest(); assert actual==sys.argv[1], f'sha256 mismatch for {sys.argv[2]}: {actual} != {sys.argv[1]}'" "$expected" "$file"
}

# 1. ps5-payload-sdk (v0.42 base) + PS5_Vulkan-dist (prebuilt RADV + libps5platform.a)
SDK_PIN="v0.42"
SDK_ZIP_URL="https://github.com/ps5-payload-dev/sdk/releases/download/v0.42/ps5-payload-sdk.zip"
SDK_ZIP_SHA="8cfbc7cd5811e719eb4f0c47eea668d3dc7b40bc8ab11c4a5031d40c23ec02da"

VULKAN_DIST_PIN="20261227-7f492b4-1ba9874-b83202b"
VULKAN_DIST_URL="https://github.com/manoboi888/PS5_Vulkan-dist/releases/download/${VULKAN_DIST_PIN}/ps5-vulkan-radv-${VULKAN_DIST_PIN}.tar.xz"
VULKAN_DIST_SHA="27738b38b0cc8156270e99a8d53f54bb775e151542e8cabaebb95a3158379c62"
VULKAN_DIST_TAR="$CACHE/ps5-vulkan-radv-${VULKAN_DIST_PIN}.tar.xz"

if [[ ! -f "$SDK_DIR/.ps5-sdk-revision" ]] || [[ "$(cat "$SDK_DIR/.ps5-sdk-revision")" != "$SDK_PIN-$VULKAN_DIST_PIN" ]]; then
    echo "==> Fetching ps5-payload-sdk ($SDK_PIN)..."
    if [[ ! -f "$CACHE/ps5-payload-sdk.zip" ]]; then
        curl -fLSs -o "$CACHE/ps5-payload-sdk.zip" "$SDK_ZIP_URL"
    fi
    verify_sha256 "$SDK_ZIP_SHA" "$CACHE/ps5-payload-sdk.zip"
    rm -rf "$SDK_DIR"
    unzip -q "$CACHE/ps5-payload-sdk.zip" -d "$DEPS"

    echo "==> Fetching PS5_Vulkan-dist ($VULKAN_DIST_PIN)..."
    if [[ ! -f "$VULKAN_DIST_TAR" ]]; then
        curl -fLSs -o "$VULKAN_DIST_TAR" "$VULKAN_DIST_URL"
    fi
    verify_sha256 "$VULKAN_DIST_SHA" "$VULKAN_DIST_TAR"
    rm -rf "$SRC/vk-dist"
    mkdir -p "$SRC/vk-dist"
    tar -xJf "$VULKAN_DIST_TAR" -C "$SRC/vk-dist"
    VK_ROOT="$SRC/vk-dist/ps5-vulkan-radv"

    cp -f "$VK_ROOT/lib/radv-local.o" "$PREFIX/lib/radv-local.o"
    rm -rf "$PREFIX/include/vulkan" "$PREFIX/include/vk_video"
    cp -a "$VK_ROOT/include/vulkan" "$PREFIX/include/vulkan"
    if [[ -d "$VK_ROOT/include/vk_video" ]]; then
        cp -a "$VK_ROOT/include/vk_video" "$PREFIX/include/vk_video"
    fi

    cp -f "$VK_ROOT/lib/libps5platform.a" "$SDK_DIR/target/lib/libps5platform.a"
    rm -rf "$SDK_DIR/target/include/ps5platform"
    cp -a "$VK_ROOT/include/ps5platform" "$SDK_DIR/target/include/ps5platform"

    echo "$SDK_PIN-$VULKAN_DIST_PIN" > "$SDK_DIR/.ps5-sdk-revision"
fi

# 2. ps5-payload-dev/SDL (pinned + patches)
SDL_PIN="ee4c47dc0d617b3bc8f35108f9956baf228a1322"
SDL_URL="https://codeload.github.com/ps5-payload-dev/SDL/tar.gz/$SDL_PIN"
SDL_SHA="869cf9d26ae7ff9f73c05762f0a5cc988655d90bd7ce9167c4d4e0d76634dd31"
SDL_DIR="$SRC/SDL-$SDL_PIN"

if [[ ! -f "$SDL_DIR/.claw2-patched" ]]; then
    echo "==> Fetching ps5-payload-dev/SDL ($SDL_PIN)..."
    if [[ ! -f "$SRC/SDL.tar.gz" ]]; then
        curl -fLSs -o "$SRC/SDL.tar.gz" "$SDL_URL"
    fi
    verify_sha256 "$SDL_SHA" "$SRC/SDL.tar.gz"
    rm -rf "$SDL_DIR"
    tar -xf "$SRC/SDL.tar.gz" --exclude='*/android-project-ant' -C "$SRC"
    for p in "$PS5_DIR/patches/sdl/"*.patch; do
        [[ -f "$p" ]] && patch --batch -d "$SDL_DIR" -p1 < "$p"
    done
    touch "$SDL_DIR/.claw2-patched"
fi

# 3. madler/zlib (pinned v1.3.1 for host native tools)
ZLIB_PIN="v1.3.1"
ZLIB_URL="https://codeload.github.com/madler/zlib/tar.gz/$ZLIB_PIN"
ZLIB_SHA="17e88863f3600672ab49182f217281b6fc4d3c762bde361935e436a95214d05c"
ZLIB_DIR="$SRC/zlib"

if [[ ! -f "$ZLIB_DIR/.zlib-pinned" ]] || [[ "$(cat "$ZLIB_DIR/.zlib-pinned")" != "$ZLIB_PIN" ]]; then
    echo "==> Fetching madler/zlib ($ZLIB_PIN)..."
    if [[ ! -f "$SRC/zlib.tar.gz" ]]; then
        curl -fLSs -o "$SRC/zlib.tar.gz" "$ZLIB_URL"
    fi
    verify_sha256 "$ZLIB_SHA" "$SRC/zlib.tar.gz"
    rm -rf "$ZLIB_DIR" "$SRC/zlib-1.3.1"
    tar -xf "$SRC/zlib.tar.gz" -C "$SRC"
    mv "$SRC/zlib-1.3.1" "$ZLIB_DIR"
    echo "$ZLIB_PIN" > "$ZLIB_DIR/.zlib-pinned"
fi

# 4. BlackBearRevived/ps5-native-app-boilerplate (pinned)
BP_PIN="3aa44e2cdd71d84d5df475fd9c0271d7c8d4bd7e"
BP_URL="https://codeload.github.com/BlackBearRevived/ps5-native-app-boilerplate/tar.gz/$BP_PIN"
BP_SHA="cc85abb1ad21f8b318d53a0a859d9d6fc6484ba3b7ea0e77934fdc5346b66101"
BP_ARCHIVE="$SRC/ps5-native-app-boilerplate.tar.gz"

if [[ ! -f "$NATIVE_DIR/.bp-pinned" ]] || [[ "$(cat "$NATIVE_DIR/.bp-pinned")" != "$BP_PIN" ]]; then
    echo "==> Fetching BlackBearRevived/ps5-native-app-boilerplate ($BP_PIN)..."
    if [[ ! -f "$BP_ARCHIVE" ]]; then
        curl -fLSs -o "$BP_ARCHIVE" "$BP_URL"
    fi
    verify_sha256 "$BP_SHA" "$BP_ARCHIVE"
    rm -rf "$SRC/bp-extract"
    mkdir -p "$SRC/bp-extract"
    tar -xf "$BP_ARCHIVE" -C "$SRC/bp-extract"
    BP_ROOT="$SRC/bp-extract/ps5-native-app-boilerplate-$BP_PIN"
    mkdir -p "$NATIVE_DIR/runtime"
    cp -f "$BP_ROOT/tooling/native/"* "$NATIVE_DIR/" 2>/dev/null || true
    cp -rf "$BP_ROOT/tooling/native/runtime/"* "$NATIVE_DIR/runtime/"
    cp -f "$BP_ROOT/tools/build-host-tools.sh" "$BP_ROOT/tools/build-lapy-helper.py" "$BP_ROOT/tools/rebuild-libc.sh" "$NATIVE_DIR/"
    cp -f "$BP_ROOT/runtime/libc.prx.sha256" "$NATIVE_DIR/runtime/"
    cp -f "$BP_ROOT/LICENSE" "$NATIVE_DIR/"
    echo "$BP_PIN" > "$NATIVE_DIR/.bp-pinned"
fi

echo "==> All PS5 dependencies ready in $DEPS and $NATIVE_DIR"
