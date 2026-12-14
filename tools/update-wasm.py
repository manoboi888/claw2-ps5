#!/usr/bin/env python3
"""Automate updating Claw2.wasm from upstream (ASM_CONSTS remapping, pins.json, and CState checks)."""
from __future__ import annotations

import argparse
from difflib import SequenceMatcher
import json
from pathlib import Path
import re
import struct
import subprocess
import urllib.request

ROOT = Path(__file__).resolve().parent.parent
PINS_PATH = ROOT / "deps" / "pins.json"
ASM_FILES = [
    ROOT / "ps5" / "src" / "asm_consts.c",
    ROOT / "ps5" / "src" / "audio_shim.c",
]
GEN_DIR = ROOT / "ps5" / "build" / "gen"
RELEASE_INDEX_URL = "https://captainclawnet.github.io/Claw2/release-index.json"


def normalize_js(body: str) -> str:
    """Normalize whitespace in a JS ASM_CONSTS function body for stable comparison."""
    return re.sub(r"\s+", " ", body).strip()


def parse_asm_consts(js_text: str) -> dict[int, str]:
    """Extract {id: body} from `var ASM_CONSTS = { ... };` in Emscripten Claw2.js."""
    m = re.search(r"\bvar\s+ASM_CONSTS\s*=\s*\{", js_text)
    if not m:
        raise RuntimeError("Could not find `var ASM_CONSTS = {` in JS file")

    pos = m.end()
    n = len(js_text)
    entries: dict[int, str] = {}

    def skip_ws_and_comments(i: int) -> int:
        while i < n:
            if js_text[i].isspace():
                i += 1
            elif js_text.startswith("//", i):
                nl = js_text.find("\n", i)
                i = n if nl < 0 else nl + 1
            elif js_text.startswith("/*", i):
                end = js_text.find("*/", i + 2)
                i = n if end < 0 else end + 2
            else:
                break
        return i

    def scan_string(i: int, quote: str) -> int:
        i += 1
        while i < n:
            ch = js_text[i]
            if ch == "\\":
                i += 2
                continue
            if ch == quote:
                return i + 1
            if quote == "`" and js_text.startswith("${", i):
                i = scan_balanced_braces(i + 1)
                continue
            i += 1
        return n

    def scan_balanced_braces(i: int) -> int:
        depth = 0
        while i < n:
            ch = js_text[i]
            if ch in ("'", '"', "`"):
                i = scan_string(i, ch)
                continue
            if js_text.startswith("//", i):
                nl = js_text.find("\n", i)
                i = n if nl < 0 else nl + 1
                continue
            if js_text.startswith("/*", i):
                end = js_text.find("*/", i + 2)
                i = n if end < 0 else end + 2
                continue
            if ch == "{":
                depth += 1
            elif ch == "}":
                depth -= 1
                if depth == 0:
                    return i + 1
            i += 1
        return n

    while pos < n:
        pos = skip_ws_and_comments(pos)
        if pos >= n or js_text[pos] == "}":
            break
        key_m = re.match(r"(\d+)\s*:", js_text[pos:])
        if not key_m:
            raise RuntimeError(f"Unexpected token in ASM_CONSTS at offset {pos}: {js_text[pos:pos+40]!r}")
        key_id = int(key_m.group(1))
        pos += key_m.end()
        pos = skip_ws_and_comments(pos)
        val_start = pos

        # Scan value until top-level ',' or '}' (respecting (), {}, [], and strings).
        paren = brace = bracket = 0
        while pos < n:
            ch = js_text[pos]
            if ch in ("'", '"', "`"):
                pos = scan_string(pos, ch)
                continue
            if js_text.startswith("//", pos):
                nl = js_text.find("\n", pos)
                pos = n if nl < 0 else nl + 1
                continue
            if js_text.startswith("/*", pos):
                end = js_text.find("*/", pos + 2)
                pos = n if end < 0 else end + 2
                continue
            if ch == "(":
                paren += 1
            elif ch == ")":
                paren -= 1
            elif ch == "{":
                brace += 1
            elif ch == "}":
                if paren == 0 and brace == 0 and bracket == 0:
                    break
                brace -= 1
            elif ch == "[":
                bracket += 1
            elif ch == "]":
                bracket -= 1
            elif ch == "," and paren == 0 and brace == 0 and bracket == 0:
                break
            pos += 1

        entries[key_id] = js_text[val_start:pos].strip()
        if pos < n and js_text[pos] == ",":
            pos += 1

    return entries


def find_used_case_ids(paths: list[Path]) -> list[int]:
    ids: list[int] = []
    seen: set[int] = set()
    for p in paths:
        text = p.read_text(encoding="utf-8")
        for m in re.finditer(r"\bcase\s+(\d+)\s*:", text):
            val = int(m.group(1))
            if val not in seen:
                seen.add(val)
                ids.append(val)
    return ids


def map_asm_consts(
    used_ids: list[int],
    old_map: dict[int, str],
    new_map: dict[int, str],
) -> tuple[dict[int, int], list[tuple[int, int, float]], list[int]]:
    """Map old ASM_CONSTS IDs to new IDs via exact normalized body, then fuzzy match."""
    norm_to_new: dict[str, list[int]] = {}
    for nid, body in new_map.items():
        norm_to_new.setdefault(normalize_js(body), []).append(nid)

    old_min = min(old_map) if old_map else 0
    old_span = max(1, (max(old_map) - old_min) if old_map else 1)
    new_min = min(new_map) if new_map else 0
    new_span = max(1, (max(new_map) - new_min) if new_map else 1)

    exact_map: dict[int, int] = {}
    fuzzy: list[tuple[int, int, float]] = []
    unmapped: list[int] = []

    for oid in used_ids:
        old_body = old_map.get(oid)
        if old_body is None:
            unmapped.append(oid)
            continue
        norm = normalize_js(old_body)
        cands = norm_to_new.get(norm)
        if cands:
            if len(cands) == 1:
                exact_map[oid] = cands[0]
            else:
                rel_old = (oid - old_min) / old_span
                best = min(cands, key=lambda c: abs(((c - new_min) / new_span) - rel_old))
                exact_map[oid] = best
            continue

        # Fuzzy fallback
        best_nid = -1
        best_ratio = 0.0
        for nid, nbody in new_map.items():
            ratio = SequenceMatcher(None, norm, normalize_js(nbody)).ratio()
            if ratio > best_ratio:
                best_ratio = ratio
                best_nid = nid
        if best_ratio >= 0.75 and best_nid >= 0:
            exact_map[oid] = best_nid
            fuzzy.append((oid, best_nid, best_ratio))
        else:
            unmapped.append(oid)

    return exact_map, fuzzy, unmapped


def rewrite_case_ids(paths: list[Path], id_map: dict[int, int], dry_run: bool) -> dict[Path, int]:
    """Perform simultaneous single-pass `case <old>:` -> `case <new>:` replacement."""
    changes: dict[Path, int] = {}
    for p in paths:
        text = p.read_text(encoding="utf-8")
        count = 0

        def repl(m: re.Match[str]) -> str:
            nonlocal count
            oid = int(m.group(1))
            nid = id_map.get(oid)
            if nid is None or nid == oid:
                return m.group(0)
            count += 1
            return f"case {nid}:"

        new_text = re.sub(r"\bcase\s+(\d+)\s*:", repl, text)
        changes[p] = count
        if count > 0 and not dry_run:
            p.write_text(new_text, encoding="utf-8")
    return changes


def fetch_js_from_git(commit: str, urls: list[str]) -> tuple[str, str]:
    """Fetch web/Claw2.js for a commit from raw GitHub URLs (tries primary then fallback)."""
    last_err: Exception | None = None
    for url in urls:
        m = re.match(r"https://github\.com/([^/]+/[^/.]+?)(?:\.git)?$", url)
        if not m:
            continue
        raw_url = f"https://raw.githubusercontent.com/{m.group(1)}/{commit}/web/Claw2.js"
        try:
            req = urllib.request.Request(raw_url, headers={"User-Agent": "claw2-ps5-updater"})
            with urllib.request.urlopen(req, timeout=30) as resp:
                return resp.read().decode("utf-8", errors="replace"), raw_url
        except Exception as e:
            last_err = e
    raise RuntimeError(f"Failed to fetch web/Claw2.js at {commit}: {last_err}")


def resolve_latest_commit(urls: list[str]) -> str:
    for url in urls:
        p = subprocess.run(["git", "ls-remote", url, "HEAD"], capture_output=True, text=True)
        if p.returncode == 0 and p.stdout.strip():
            return p.stdout.strip().split()[0]
    raise RuntimeError(f"Could not resolve HEAD from {urls}")


def check_generated_c_invariants(gen_dir: Path) -> list[str]:
    """Verify CClawMgr::refreshSocialPresence offsets and state ID table in ps5/build/gen/Claw2_*.c."""
    issues: list[str] = []
    shards = sorted(gen_dir.glob("Claw2_*.c"))
    if not shards:
        return [f"No Claw2_*.c shards found in {gen_dir} (run tools/test-core.sh first)"]

    sig = "void w2c_Claw2_CClawMgr0x3A0x3ArefreshSocialPresence0x280x29(w2c_Claw2* instance, u32 var_p0) {"
    found_shard: Path | None = None
    found_text = ""
    for s in shards:
        txt = s.read_text(encoding="utf-8")
        if sig in txt:
            found_shard = s
            found_text = txt
            break

    if found_shard is None:
        issues.append("Missing w2c_Claw2_CClawMgr0x3A0x3ArefreshSocialPresence0x280x29 in Claw2_*.c")
        return issues

    idx = found_text.index(sig)
    fn_slice = found_text[idx : idx + 2500]
    if "+ 156u)" not in fn_slice:
        issues.append(f"{found_shard.name}: refreshSocialPresence no longer loads activeState at +156u (check wasi_posix.c)")
    if "+ 24u)" not in found_text[idx : idx + 6000]:
        issues.append(f"{found_shard.name}: refreshSocialPresence vtable +24u check not found (check wasi_posix.c)")

    # Verify state ID table (3 = single-player, 4 = multiplayer) in Claw2_0.c rodata if present.
    c0 = gen_dir / "Claw2_0.c"
    if c0.exists():
        t0 = c0.read_text(encoding="utf-8")
        loads = re.findall(r"LOAD_DATA\(instance->w2c_memory,\s*(\d+)u?,\s*(data_segment_data_\w+),\s*(\d+)\)", t0)
        mem: dict[int, bytes] = {}
        for base, name, _ in loads:
            m = re.search(rf"{name}\[\]\s*=\s*\{{([^}}]+)\}}", t0)
            if m:
                mem[int(base)] = bytes(int(x, 16) for x in re.findall(r"0x[0-9a-fA-F]+", m.group(1)))

        def read_u32(addr: int) -> int | None:
            for b, bs in mem.items():
                if b <= addr and addr + 4 <= b + len(bs):
                    return struct.unpack_from("<I", bs, addr - b)[0]
            return None

        def read_cstr(addr: int | None) -> str | None:
            if addr is None:
                return None
            for b, bs in mem.items():
                if b <= addr < b + len(bs):
                    end = bs.find(b"\x00", addr - b)
                    return bs[addr - b : end].decode("utf-8", errors="replace")
            return None

        # Find state table offset used in `Game state active:` logger call
        gm = re.search(r"var_i1 = i32_load\([^,]+,\s*\(u64\)\(var_i1\) \+ (\d+)u\);\s*\} else \{\s*var_i1 = \d+u;\s*\}\s*i32_store\([^)]+\);\s*var_i0 = 110576u;", t0)
        tbl_addr = int(gm.group(1)) if gm else 690380
        s3 = read_cstr(read_u32(tbl_addr + 3 * 4))
        s4 = read_cstr(read_u32(tbl_addr + 4 * 4))
        if s3 != "single-player" or s4 != "multiplayer":
            issues.append(f"State ID table mismatch at {tbl_addr}: 3={s3!r}, 4={s4!r} (expected 'single-player', 'multiplayer')")

    return issues


def sync_asset_packs(pins: dict, dry_run: bool) -> list[str]:
    req = urllib.request.Request(RELEASE_INDEX_URL, headers={"User-Agent": "claw2-ps5-updater"})
    with urllib.request.urlopen(req, timeout=30) as resp:
        idx = json.loads(resp.read().decode("utf-8"))
    packs = pins["assets_packs"]["packs"]
    updates: list[str] = []
    for item in idx.get("packs", idx if isinstance(idx, list) else []):
        name = item.get("name")
        tag = item.get("tag") or item.get("version")
        if name in packs and tag and packs[name] != tag:
            updates.append(f"{name}: {packs[name]} -> {tag}")
            if not dry_run:
                packs[name] = tag
    return updates


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    src = parser.add_mutually_exclusive_group(required=True)
    src.add_argument("--commit", help="Target upstream Claw2 commit SHA")
    src.add_argument("--latest", action="store_true", help="Resolve latest upstream Claw2 HEAD")
    src.add_argument("--new-js", type=Path, help="Path to new Claw2.js (for offline testing)")
    parser.add_argument("--old-js", type=Path, help="Path to old Claw2.js (defaults to fetching pinned commit)")
    parser.add_argument("--sync-assets", action="store_true", help="Sync assets_packs tags from release-index.json")
    parser.add_argument("--check-gen", action="store_true", help="Verify CClawMgr state hook invariants in ps5/build/gen")
    parser.add_argument("--dry-run", action="store_true", help="Report changes without modifying any files")
    args = parser.parse_args()

    pins = json.loads(PINS_PATH.read_text(encoding="utf-8"))
    claw2_src = next(s for s in pins["sources"] if s["name"] == "Claw2")
    old_commit = claw2_src["pin"]
    urls = [claw2_src["url"], claw2_src.get("fallback_url", "")]

    if args.old_js:
        old_js_text = args.old_js.read_text(encoding="utf-8")
        old_label = str(args.old_js)
    else:
        old_js_text, old_label = fetch_js_from_git(old_commit, urls)

    new_commit = old_commit
    if args.new_js:
        new_js_text = args.new_js.read_text(encoding="utf-8")
        new_label = str(args.new_js)
    else:
        new_commit = resolve_latest_commit(urls) if args.latest else args.commit
        new_js_text, new_label = fetch_js_from_git(new_commit, urls)

    old_map = parse_asm_consts(old_js_text)
    new_map = parse_asm_consts(new_js_text)
    used_ids = find_used_case_ids(ASM_FILES)

    id_map, fuzzy, unmapped = map_asm_consts(used_ids, old_map, new_map)
    file_changes = rewrite_case_ids(ASM_FILES, id_map, dry_run=args.dry_run)

    print(f"Old JS: {old_label} ({len(old_map)} ASM_CONSTS)")
    print(f"New JS: {new_label} ({len(new_map)} ASM_CONSTS)")
    print(f"Used in C: {len(used_ids)} | Mapped: {len(id_map)} | Fuzzy: {len(fuzzy)} | Unmapped: {len(unmapped)}")

    for oid, nid, ratio in fuzzy:
        print(f"  [FUZZY {ratio:.2f}] {oid} -> {nid}: {new_map[nid][:80]}")
    for oid in unmapped:
        snippet = old_map.get(oid, "<not in old JS>")[:80]
        print(f"  [UNMAPPED] {oid}: {snippet}")

    old_norms = {normalize_js(v) for v in old_map.values()}
    brand_new = [(nid, body) for nid, body in sorted(new_map.items()) if normalize_js(body) not in old_norms]
    if brand_new:
        print(f"Brand new upstream ASM_CONSTS entries ({len(brand_new)}):")
        for nid, body in brand_new[:25]:
            print(f"  [NEW] {nid}: {normalize_js(body)[:90]}")

    for p, cnt in file_changes.items():
        print(f"  {p.relative_to(ROOT)}: {cnt} case IDs {'would update' if args.dry_run else 'updated'}")

    if new_commit != old_commit:
        print(f"  deps/pins.json Claw2 pin: {old_commit[:12]} -> {new_commit[:12]}")
        if not args.dry_run:
            claw2_src["pin"] = new_commit

    if args.sync_assets:
        pack_updates = sync_asset_packs(pins, dry_run=args.dry_run)
        print(f"Asset pack tag updates: {pack_updates or 'none'}")

    if not args.dry_run and (new_commit != old_commit or args.sync_assets):
        PINS_PATH.write_text(json.dumps(pins, indent=2) + "\n", encoding="utf-8")

    if args.check_gen:
        issues = check_generated_c_invariants(GEN_DIR)
        if issues:
            print("Generated C invariant warnings:")
            for iss in issues:
                print(f"  [WARN] {iss}")
        else:
            print("[check-gen] CClawMgr::refreshSocialPresence (+156u/+24u) and state ID table (3/4) OK")

    return 1 if unmapped else 0


if __name__ == "__main__":
    raise SystemExit(main())
