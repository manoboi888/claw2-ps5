#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
PINS="$ROOT_DIR/deps/pins.json"

cmd=${1:-}
shift || true

case "$cmd" in
  get)
    key=${1:?Usage: pins.sh get <dot.key>}
    python3 - "$PINS" "$key" <<'PY'
import json, sys
d = json.load(open(sys.argv[1]))
cur = d
for part in sys.argv[2].split("."):
    cur = cur[part]
print(cur)
PY
    ;;
  fetch-claw2)
    dest=""
    while (($#)); do
      case "$1" in
        --dest) dest=$2; shift 2 ;;
        *) echo "Unknown arg: $1" >&2; exit 2 ;;
      esac
    done
    [[ -n "$dest" ]] || { echo "Missing --dest" >&2; exit 2; }
    read -r url pin < <(python3 - "$PINS" <<'PY'
import json, sys
d = json.load(open(sys.argv[1]))
s = next(x for x in d["sources"] if x["name"] == "Claw2")
print(s["url"], s["pin"])
PY
)
    if [[ ! -d "$dest/.git" ]]; then
      git clone --filter=blob:none "$url" "$dest"
    fi
    git -C "$dest" fetch --depth 1 origin "$pin"
    git -C "$dest" checkout -q "$pin"
    ;;
  *)
    echo "Usage: pins.sh {get <key>|fetch-claw2 --dest <dir>}" >&2
    exit 2
    ;;
esac
