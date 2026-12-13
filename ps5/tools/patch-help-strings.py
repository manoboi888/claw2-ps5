#!/usr/bin/env python3
"""Augment [HELP] entries in LangAssets/*/STRINGS.INI with DualSense controls."""
from __future__ import annotations

import argparse
from pathlib import Path

# Map each [HELP] key to (DualSense key label, optional description suffix).
GAMEPAD_BINDINGS: dict[str, tuple[str, str | None]] = {
    "MOVE_LEFT": ("D-PAD LEFT", None),
    "MOVE_RIGHT": ("D-PAD RIGHT", None),
    "CLIMB_UP": ("D-PAD UP", None),
    "CLIMB_DOWN": ("D-PAD DOWN", None),
    "JUMP": ("CROSS", None),
    "HAND_ATTACK": ("SQUARE", None),
    "PICK_UP": ("SQUARE + UP", None),
    "PROJECTILE_ATTACK": ("CIRCLE", None),
    "SWITCH_PROJECTILE": ("TRIANGLE / R1", None),
    "INCREASE_PLAY_AREA": ("L1 + R1", "TOGGLE 16:9 / 4:3"),
    "DECREASE_PLAY_AREA": ("OPTIONS", "PAUSE / MENU"),
    "HELP": ("CIRCLE", "MENU BACK"),
}


def patch_ini_text(text: str) -> tuple[str, bool]:
    """Append DualSense labels to [HELP] entries in one STRINGS.INI file (idempotent)."""
    newline = "\r\n" if "\r\n" in text else "\n"
    lines = text.splitlines()
    in_help = False
    changed = False
    out: list[str] = []

    for line in lines:
        stripped = line.strip()
        if stripped.startswith("[") and stripped.endswith("]"):
            in_help = stripped.upper() == "[HELP]"
            out.append(line)
            continue

        if in_help and "=" in line and "|" in line:
            lhs, rhs = line.split("=", 1)
            key = lhs.strip()
            if key in GAMEPAD_BINDINGS:
                val = rhs.strip()
                key_col, desc_col = val.split("|", 1)
                gp_label, desc_note = GAMEPAD_BINDINGS[key]
                if gp_label not in key_col:
                    key_col = f"{key_col.rstrip()} / {gp_label}"
                    if desc_note and desc_note not in desc_col:
                        desc_col = f"{desc_col.rstrip()} ({desc_note})"
                    out.append(f"{key} = {key_col}|{desc_col}")
                    changed = True
                    continue

        out.append(line)

    result = newline.join(out)
    if text.endswith(("\r\n", "\n")):
        result += newline
    return result, changed


def patch_help_strings(assets_root: Path) -> int:
    """Patch all LangAssets/*/STRINGS.INI files under assets_root."""
    lang_dir = assets_root / "LangAssets"
    if not lang_dir.is_dir():
        return 0
    updated = 0
    for ini_path in sorted(lang_dir.glob("*/STRINGS.INI")):
        raw = ini_path.read_text(encoding="utf-8", errors="replace")
        patched, changed = patch_ini_text(raw)
        if changed:
            ini_path.write_text(patched, encoding="utf-8")
            updated += 1
    return updated


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--assets",
        type=Path,
        default=Path(__file__).resolve().parent.parent / "assets",
    )
    args = parser.parse_args()
    count = patch_help_strings(args.assets)
    print(f"[patch-help-strings] Updated {count} STRINGS.INI file(s) with DualSense controls")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
