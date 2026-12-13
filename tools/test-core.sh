#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
CLAW2_DIR=${1:-"$ROOT_DIR/.cache/Claw2"}

if [[ ! -f "$CLAW2_DIR/web/Claw2.wasm" ]]; then
  bash "$ROOT_DIR/tools/pins.sh" fetch-claw2 --dest "$CLAW2_DIR"
fi

echo "==> Transpiling web/Claw2.wasm via wasm2c..."
mkdir -p "$ROOT_DIR/ps5/build/gen"
wasm2c --module-name=Claw2 --num-outputs=8 "$CLAW2_DIR/web/Claw2.wasm" -o "$ROOT_DIR/ps5/build/gen/Claw2.c"
python3 "$ROOT_DIR/ps5/tools/optimize-wasm2c.py" "$ROOT_DIR/ps5/build/gen/Claw2-impl.h"
cp -f /usr/include/wasm-rt.h "$ROOT_DIR/ps5/build/gen/wasm-rt.h" 2>/dev/null || true

echo "==> Building claw2-host..."
cmake -S "$ROOT_DIR/ps5" -B "$ROOT_DIR/ps5/build/host" -G Ninja
cmake --build "$ROOT_DIR/ps5/build/host" --target claw2-host
test -x "$ROOT_DIR/ps5/build/host/claw2-host"
echo "==> Host checks passed!"
