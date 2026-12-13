#!/usr/bin/env bash
set -euo pipefail

PS5_DIR=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
DEPS="$PS5_DIR/.deps"
SRC="$DEPS/src"
CACHE="$DEPS/cache"
SDK_DIR="$DEPS/ps5-payload-sdk"
NATIVE_DIR="$PS5_DIR/native"

mkdir -p "$DEPS" "$SRC" "$CACHE" "$NATIVE_DIR"

# 1. ps5-payload-sdk (pinned v0.42-derived)
SDK_PIN="611893fc25ef3e138f5bc2c90d829d8b58174cd2"
SDK_ZIP_URL="https://github.com/ps5-payload-dev/sdk/releases/download/v0.42/ps5-payload-sdk.zip"
SDK_ZIP_SHA="8cfbc7cd5811e719eb4f0c47eea668d3dc7b40bc8ab11c4a5031d40c23ec02da"

if [[ ! -f "$SDK_DIR/.ps5-sdk-revision" ]] || [[ "$(cat "$SDK_DIR/.ps5-sdk-revision")" != "$SDK_PIN" ]]; then
    echo "==> Fetching ps5-payload-sdk ($SDK_PIN)..."
    if [[ ! -f "$CACHE/ps5-payload-sdk.zip" ]]; then
        curl -fLSs -o "$CACHE/ps5-payload-sdk.zip" "$SDK_ZIP_URL"
    fi
    echo "$SDK_ZIP_SHA  $CACHE/ps5-payload-sdk.zip" | sha256sum --check --strict || \
        python3 -c "import hashlib,sys; assert hashlib.sha256(open(sys.argv[2],'rb').read()).hexdigest()==sys.argv[1]" "$SDK_ZIP_SHA" "$CACHE/ps5-payload-sdk.zip"
    rm -rf "$SDK_DIR"
    unzip -q "$CACHE/ps5-payload-sdk.zip" -d "$DEPS"
    if [[ ! -d "$SDK_DIR" ]] && [[ -d "$DEPS/ps5-payload-sdk" ]]; then :; fi
    # Overlay pinned git commit headers/crt/scripts if needed
    if [[ ! -d "$SRC/sdk-git/.git" ]]; then
        git clone --depth 1 https://github.com/ps5-payload-dev/sdk.git "$SRC/sdk-git" || true
    fi
    git -C "$SRC/sdk-git" fetch --depth 1 origin "$SDK_PIN"
    git -C "$SRC/sdk-git" checkout --detach "$SDK_PIN"
    cp -a "$SRC/sdk-git/crt" "$SDK_DIR/" 2>/dev/null || true
    cp -a "$SRC/sdk-git/include" "$SDK_DIR/target/" 2>/dev/null || true
    echo "$SDK_PIN" > "$SDK_DIR/.ps5-sdk-revision"
fi

# 2. ps5-payload-dev/SDL (pinned + patches from fallout2-ce-ps5)
SDL_PIN="ee4c47dc0d617b3bc8f35108f9956baf228a1322"
SDL_URL="https://codeload.github.com/ps5-payload-dev/SDL/tar.gz/$SDL_PIN"
SDL_SHA="869cf9d26ae7ff9f73c05762f0a5cc988655d90bd7ce9167c4d4e0d76634dd31"
SDL_DIR="$SRC/SDL-$SDL_PIN"

if [[ ! -f "$SDL_DIR/.claw2-patched" ]]; then
    echo "==> Fetching ps5-payload-dev/SDL ($SDL_PIN)..."
    if [[ ! -f "$SRC/SDL.tar.gz" ]]; then
        curl -fLSs -o "$SRC/SDL.tar.gz" "$SDL_URL"
    fi
    python3 -c "import hashlib,sys; assert hashlib.sha256(open(sys.argv[2],'rb').read()).hexdigest()==sys.argv[1]" "$SDL_SHA" "$SRC/SDL.tar.gz"
    rm -rf "$SDL_DIR"
    tar -xf "$SRC/SDL.tar.gz" --exclude='*/android-project-ant' -C "$SRC"
    for p in "$PS5_DIR/patches/sdl/"*.patch; do
        [[ -f "$p" ]] && patch --batch -d "$SDL_DIR" -p1 < "$p"
    done
    touch "$SDL_DIR/.claw2-patched"
fi

# 3. manoboi888/ps5-native-app-boilerplate (pinned)
BP_PIN="44ae1dab529654eac795d2a7c4f5a0425102b8d7"
BP_URL="https://codeload.github.com/manoboi888/ps5-native-app-boilerplate/tar.gz/$BP_PIN"
BP_ARCHIVE="$SRC/ps5-native-app-boilerplate.tar.gz"

if [[ ! -f "$NATIVE_DIR/.bp-pinned" ]] || [[ "$(cat "$NATIVE_DIR/.bp-pinned")" != "$BP_PIN" ]]; then
    echo "==> Fetching ps5-native-app-boilerplate ($BP_PIN)..."
    if [[ ! -f "$BP_ARCHIVE" ]]; then
        curl -fLSs -o "$BP_ARCHIVE" "$BP_URL"
    fi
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
