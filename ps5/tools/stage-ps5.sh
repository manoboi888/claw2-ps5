#!/usr/bin/env bash
set -euo pipefail

PS5_DIR=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
REPO_DIR=$(dirname "$PS5_DIR")
OUT_DIR=${1:-"$REPO_DIR/dist"}
TITLE_ID="PPSA99743"

TOOL="$PS5_DIR/build/native/ps5-native-tool"
LIBC_PRX="$PS5_DIR/build/native/libc.prx"
INPUT_BIN="$PS5_DIR/build/ps5/claw2-ps5"
PARAM_JSON="$PS5_DIR/sce_sys/param.json"
ICON_SRC="${CLAW2_SRC:-$REPO_DIR/.cache/Claw2}/web/icons/claw-512.png"
if [[ ! -f "$ICON_SRC" && -f "$REPO_DIR/web/icons/claw-512.png" ]]; then
  ICON_SRC="$REPO_DIR/web/icons/claw-512.png"
fi
ASSETS_DIR="$PS5_DIR/assets"

[[ -x "$TOOL" ]] || { echo "Missing $TOOL; run build-ps5.sh first" >&2; exit 1; }
[[ -f "$LIBC_PRX" ]] || { echo "Missing $LIBC_PRX; run build-ps5.sh first" >&2; exit 1; }
[[ -f "$INPUT_BIN" ]] || { echo "Missing $INPUT_BIN; run build-ps5.sh first" >&2; exit 1; }
[[ -d "$ASSETS_DIR/BaseAssets" ]] || { echo "Missing $ASSETS_DIR/BaseAssets; run fetch-assets.py first" >&2; exit 1; }

STAGE="$OUT_DIR/$TITLE_ID"
rm -rf "$STAGE" "$OUT_DIR/$TITLE_ID.zip" "$OUT_DIR/$TITLE_ID.zip.sha256" "$OUT_DIR/self-inspect.txt"
mkdir -p "$STAGE/sce_sys" "$STAGE/sce_module" "$STAGE/assets"

echo "==> Signing eboot.bin (FSELF)..."
"$TOOL" self --sign --in "$INPUT_BIN" --out "$STAGE/eboot.bin" --magic 0x1D3D154F
"$TOOL" self --inspect --file "$STAGE/eboot.bin" > "$OUT_DIR/self-inspect.txt"
grep -Fx 'integrity: valid' "$OUT_DIR/self-inspect.txt"

"$TOOL" self --extract --file "$STAGE/eboot.bin" --out "$OUT_DIR/.extracted.elf"
rm -f "$OUT_DIR/.extracted.elf"

cp "$LIBC_PRX" "$STAGE/sce_module/libc.prx"
cp "$PARAM_JSON" "$STAGE/sce_sys/param.json"

echo "==> Converting icon0.png to 512x512 8-bit RGB PNG..."
python3 - "$ICON_SRC" "$STAGE/sce_sys/icon0.png" <<'PY'
import struct, sys
from PIL import Image

img = Image.open(sys.argv[1]).convert("RGBA")
bg = Image.new("RGB", (512, 512), (0, 0, 0))
img_resized = img.resize((512, 512), Image.Resampling.LANCZOS)
bg.paste(img_resized, (0, 0), img_resized)
bg.save(sys.argv[2], format="PNG", optimize=False)

data = open(sys.argv[2], "rb").read()
assert struct.unpack_from(">II", data, 16) == (512, 512)
assert data[24:26] == b"\x08\x02", f"Expected 8-bit RGB, got {data[24:26]}"
print("icon0.png verified: 512x512 8-bit RGB")
PY

echo "==> Copying verified Claw2 assets (BaseAssets + LangAssets)..."
cp -a "$ASSETS_DIR/BaseAssets" "$STAGE/assets/"
mkdir -p "$STAGE/assets/BaseAssets/LEVEL"{1..14} "$STAGE/assets/BaseAssets/TILES/LEVEL"{1..14}
cp -a "$ASSETS_DIR/LangAssets" "$STAGE/assets/"

echo "==> Packing $OUT_DIR/$TITLE_ID.zip..."
(cd "$OUT_DIR" && zip -q -r "$TITLE_ID.zip" "$TITLE_ID" && sha256sum "$TITLE_ID.zip" > "$TITLE_ID.zip.sha256")
ls -lh "$OUT_DIR/$TITLE_ID/eboot.bin" "$OUT_DIR/$TITLE_ID/sce_module/libc.prx" "$OUT_DIR/$TITLE_ID.zip"
cat "$OUT_DIR/$TITLE_ID.zip.sha256"
