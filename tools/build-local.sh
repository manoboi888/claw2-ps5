#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
CACHE_DIR="$ROOT_DIR/.cache"
OUT_DIR="$ROOT_DIR/dist"

while (($#)); do
  case "$1" in
    --print-image-tag)
      echo "claw2-ps5-builder:$(cat "$ROOT_DIR/Dockerfile" "$ROOT_DIR/deps/apt-packages.txt" | sha256sum | cut -c1-12)"
      exit 0
      ;;
    --cache) CACHE_DIR=$2; shift 2 ;;
    --out) OUT_DIR=$2; shift 2 ;;
    *) echo "Unknown arg: $1" >&2; exit 2 ;;
  esac
done

TAG="claw2-ps5-builder:$(cat "$ROOT_DIR/Dockerfile" "$ROOT_DIR/deps/apt-packages.txt" | sha256sum | cut -c1-12)"
if ! docker image inspect "$TAG" >/dev/null 2>&1; then
  echo "==> Building pinned Docker image $TAG..."
  docker build --platform linux/amd64 -t "$TAG" "$ROOT_DIR"
fi

mkdir -p "$CACHE_DIR" "$OUT_DIR"
CLAW2_DIR="$CACHE_DIR/Claw2"
bash "$ROOT_DIR/tools/pins.sh" fetch-claw2 --dest "$CLAW2_DIR"

docker run --rm --platform linux/amd64 \
  -v "$ROOT_DIR:/work" -v "$CLAW2_DIR:/claw2-src:ro" -v "$OUT_DIR:/out" \
  -e CLAW2_SRC=/claw2-src \
  -w /work/ps5 "$TAG" bash -c '
    set -euo pipefail
    mkdir -p build/gen
    wasm2c --module-name=Claw2 --num-outputs=8 /claw2-src/web/Claw2.wasm -o build/gen/Claw2.c
    python3 tools/optimize-wasm2c.py build/gen/Claw2-impl.h
    bash tools/fetch-deps.sh
    python3 tools/fetch-assets.py
    bash tools/build-ps5.sh
    bash tools/stage-ps5.sh /out
  '
