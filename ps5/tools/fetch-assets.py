#!/usr/bin/env python3
"""Download and SHA-256 verify Claw2 assets from GitHub Releases into ps5/assets/."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import re
import time
from urllib.error import HTTPError, URLError
from urllib.parse import urlsplit
from urllib.request import Request, urlopen

LANGUAGES = ('BR', 'DE', 'EN', 'ES', 'JP', 'PL', 'RU')
MAX_FILE = 256 * 1024 * 1024


def sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def download(url: str, limit: int, token: str | None = None) -> bytes:
    headers = {'User-Agent': 'Claw2-PS5-Packager', 'Accept': 'application/vnd.github+json'}
    if token and urlsplit(url).netloc == 'api.github.com':
        headers['Authorization'] = 'Bearer ' + token
    for attempt in range(4):
        try:
            with urlopen(Request(url, headers=headers), timeout=120) as response:
                data = response.read(limit + 1)
                if len(data) > limit:
                    raise ValueError(f'Asset exceeds size limit: {url}')
                return data
        except (HTTPError, URLError, TimeoutError) as error:
            if isinstance(error, HTTPError) and error.code not in (429, 500, 502, 503, 504):
                raise
            if attempt == 3:
                raise
            time.sleep(2 ** attempt)
    raise RuntimeError('Unreachable')


def fetch_pack(pack: str, out_root: Path, token: str | None = None) -> tuple[int, int]:
    release = json.loads(
        download(f'https://api.github.com/repos/captainclawnet/{pack}/releases/latest', 2 * 1024 * 1024, token)
    )
    tag = release['tag_name']
    base = f'https://github.com/captainclawnet/{pack}/releases/download/{tag}/'
    raw = download(base + 'manifest.json', 2 * 1024 * 1024)
    manifest = json.loads(raw)

    install_root = manifest['install_root']
    files = manifest['files']
    total_bytes = 0

    def fetch_one(entry: dict) -> int:
        rel = entry['path']
        dest = out_root / install_root / rel
        if dest.is_file() and dest.stat().st_size == entry['size']:
            if sha(dest.read_bytes()) == entry['sha256']:
                return entry['size']
        data = download(base + entry['asset'], entry['size'])
        if len(data) != entry['size'] or sha(data) != entry['sha256']:
            raise ValueError(f'Digest/size mismatch for {pack}/{rel}')
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(data)
        return entry['size']

    with ThreadPoolExecutor(max_workers=6) as pool:
        sizes = list(pool.map(fetch_one, files))
    total_bytes = sum(sizes)
    print(f'[{pack} {tag}] {len(files)} files, {total_bytes / (1024*1024):.2f} MiB -> {out_root / install_root}')
    return len(files), total_bytes


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, default=Path(__file__).resolve().parent.parent / 'assets')
    parser.add_argument('--languages', nargs='+', default=['EN'], choices=LANGUAGES)
    parser.add_argument('--all-languages', action='store_true')
    args = parser.parse_args()

    langs = LANGUAGES if args.all_languages else tuple(args.languages)
    packs = ('BaseAssets', 'Strings', *langs)
    token = os.environ.get('GH_TOKEN') or os.environ.get('GITHUB_TOKEN')

    args.out.mkdir(parents=True, exist_ok=True)
    total_files = 0
    total_bytes = 0
    for pack in packs:
        count, size = fetch_pack(pack, args.out, token)
        total_files += count
        total_bytes += size
    print(f'Total: {total_files} files, {total_bytes / (1024*1024):.2f} MiB')


if __name__ == '__main__':
    main()
