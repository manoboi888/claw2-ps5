#!/usr/bin/env python3
"""Download and extract zipped Claw2 asset packs from manoboi888/claw2-assets-packs."""
from __future__ import annotations

import argparse
import io
import json
from pathlib import Path
import subprocess
import sys
import time
from urllib.error import HTTPError, URLError
from urllib.request import Request, urlopen
import zipfile

LANGUAGES = ("BR", "DE", "EN", "ES", "JP", "PL", "RU")
MAX_ZIP_BYTES = 512 * 1024 * 1024


def download(url: str, limit: int = MAX_ZIP_BYTES) -> bytes:
    headers = {"User-Agent": "Claw2-PS5-Packager"}
    for attempt in range(5):
        try:
            with urlopen(Request(url, headers=headers), timeout=180) as response:
                data = response.read(limit + 1)
                if len(data) > limit:
                    raise ValueError(f"Asset zip exceeds size limit: {url}")
                return data
        except (HTTPError, URLError, TimeoutError) as error:
            if isinstance(error, HTTPError) and error.code not in (429, 500, 502, 503, 504):
                raise
            if attempt == 4:
                raise
            time.sleep(2**attempt)
    raise RuntimeError("Unreachable")


def load_assets_config(pins_path: Path) -> tuple[str, str, dict[str, str]]:
    pins = json.loads(pins_path.read_text(encoding="utf-8"))
    cfg = pins["assets_packs"]
    return cfg["repo"], cfg["release"], cfg["packs"]


def fetch_pack_zip(repo: str, release: str, pack: str, tag: str, out_root: Path) -> int:
    stamp_dir = out_root / ".stamps"
    stamp_dir.mkdir(parents=True, exist_ok=True)
    stamp_file = stamp_dir / f"{pack}.tag"
    if stamp_file.is_file() and stamp_file.read_text(encoding="utf-8").strip() == tag:
        print(f"[{pack} {tag}] already extracted")
        return 0

    zip_name = f"{pack}-{tag}.zip"
    url = f"https://github.com/{repo}/releases/download/{release}/{zip_name}"
    print(f"[{pack} {tag}] downloading {url}...")
    raw = download(url)
    with zipfile.ZipFile(io.BytesIO(raw)) as zf:
        zf.extractall(out_root)
        count = len(zf.infolist())
    stamp_file.write_text(f"{tag}\n", encoding="utf-8")
    print(f"[{pack} {tag}] extracted {count} files ({len(raw) / (1024 * 1024):.2f} MiB zip)")
    return count


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--out",
        type=Path,
        default=Path(__file__).resolve().parent.parent / "assets",
    )
    parser.add_argument(
        "--pins",
        type=Path,
        default=Path(__file__).resolve().parent.parent.parent / "deps" / "pins.json",
    )
    parser.add_argument("--languages", nargs="+", default=["EN"], choices=LANGUAGES)
    parser.add_argument("--all-languages", action="store_true")
    args = parser.parse_args()

    repo, release, pack_tags = load_assets_config(args.pins)
    langs = LANGUAGES if args.all_languages else tuple(args.languages)
    packs = ("BaseAssets", "Strings", *langs)

    args.out.mkdir(parents=True, exist_ok=True)
    total_files = 0
    for pack in packs:
        total_files += fetch_pack_zip(repo, release, pack, pack_tags[pack], args.out)

    subprocess.run(
        [sys.executable, str(Path(__file__).with_name("patch-help-strings.py")), "--assets", str(args.out)],
        check=True,
    )
    print(f"Assets ready in {args.out} (extracted={total_files} files)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
