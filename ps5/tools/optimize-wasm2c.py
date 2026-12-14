#!/usr/bin/env python3
"""Optimize wasm2c-generated Claw2-impl.h by removing per-load asm barriers and per-call type memcmp."""
from __future__ import annotations

import argparse
from pathlib import Path
import re


def optimize_impl_header(path: Path) -> bool:
    text = path.read_text(encoding="utf-8")
    orig = text

    # 1. Remove FORCE_READ_INT / FORCE_READ_FLOAT inline asm barriers so Clang can vectorize loops.
    text = re.sub(
        r'#define FORCE_READ_INT\(var\) __asm__\("" ::"r"\(var\)\);',
        '#define FORCE_READ_INT(var)',
        text,
    )
    text = re.sub(
        r'#define FORCE_READ_FLOAT\(var\) __asm__\("" ::"[rf]"\(var\)\);',
        '#define FORCE_READ_FLOAT(var)',
        text,
    )

    # 2. Remove 32-byte memcmp on every CALL_INDIRECT for this validated static Wasm module.
    text = re.sub(
        r'#define CHECK_CALL_INDIRECT\(table, ft, x\)\s*\\\n'
        r'\s*\(LIKELY\(\(x\) < table\.size && table\.data\[x\]\.func &&\s*\\\n'
        r'\s*func_types_eq\(ft, table\.data\[x\]\.func_type\)\) \|\|\s*\\\n'
        r'\s*TRAP\(CALL_INDIRECT\)\)',
        '#define CHECK_CALL_INDIRECT(table, ft, x) ((void)0)',
        text,
    )

    # 3. Use hoisted non-aliasing linear memory base in little-endian DEFINE_LOAD / DEFINE_STORE.
    if 'claw_mem_base' not in text:
        le_block_pattern = (
            r'(#define LOAD_DATA\(m, o, i, s\)\s+\\\n'
            r'\s*do \{\s+\\\n'
            r'\s*RANGE_CHECK\(\(&m\), o, s\);\s+\\\n'
            r'\s*load_data\(&\(m\.data\[o\]\), i, s\);\s+\\\n'
            r'\s*\} while \(0\)\n)'
            r'(#define DEFINE_LOAD\(name, t1, t2, t3, force_read\)\s+\\\n'
            r'\s*static inline t3 name\(wasm_rt_memory_t\* mem, u64 addr\) \{\s+\\\n'
            r'\s*MEMCHECK\(mem, addr, t1\);\s+\\\n'
            r'\s*t1 result;\s+\\\n'
            r'\s*wasm_rt_memcpy\(&result, )&mem->data\[addr\](, sizeof\(t1\)\);\s+\\\n'
            r'\s*force_read\(result\);\s+\\\n'
            r'\s*return \(t3\)\(t2\)result;\s+\\\n'
            r'\s*\}\n\n'
            r'#define DEFINE_STORE\(name, t1, t2\)\s+\\\n'
            r'\s*static inline void name\(wasm_rt_memory_t\* mem, u64 addr, t2 value\) \{\s+\\\n'
            r'\s*MEMCHECK\(mem, addr, t1\);\s+\\\n'
            r'\s*t1 wrapped = \(t1\)value;\s+\\\n'
            r'\s*wasm_rt_memcpy\()&mem->data\[addr\](, &wrapped, sizeof\(t1\)\);\s+\\\n'
            r'\s*\})'
        )
        helper = (
            'extern uint8_t* g_wasm_mem_base;\n'
            'static inline uint8_t* claw_mem_base(const wasm_rt_memory_t* mem) {\n'
            '#if defined(__x86_64__) && defined(__GNUC__)\n'
            '  (void)mem;\n'
            '  uint8_t* base;\n'
            '  __asm__("movq g_wasm_mem_base(%%rip), %0" : "=r"(base));\n'
            '  return base;\n'
            '#else\n'
            '  return mem->data;\n'
            '#endif\n'
            '}\n'
        )
        new_text, count = re.subn(
            le_block_pattern,
            r'\1' + helper + r'\2&claw_mem_base(mem)[addr]\3&claw_mem_base(mem)[addr]\4',
            text,
            count=1,
        )
        if count != 1:
            raise RuntimeError(f"Failed to patch DEFINE_LOAD/DEFINE_STORE in {path} (matches={count})")
        text = new_text

    # 4. Use hoisted linear memory base in memory_fill and memory_copy as well.
    text = text.replace(
        'memset(mem->data + d, val, n);',
        'memset(claw_mem_base(mem) + d, val, n);',
    )
    text = text.replace(
        'memmove(dest->data + dest_addr, src->data + src_addr, n);',
        'memmove(claw_mem_base(dest) + dest_addr, claw_mem_base(src) + src_addr, n);',
    )

    if text == orig:
        return False
    path.write_text(text, encoding="utf-8")
    return True


STATE_REFRESH_SIG = (
    "void w2c_Claw2_CClawMgr0x3A0x3ArefreshSocialPresence0x280x29"
    "(w2c_Claw2* instance, u32 var_p0) {\n"
)


def hook_state_refresh(shard_path: Path) -> bool:
    text = shard_path.read_text(encoding="utf-8")
    if "claw_on_state_refresh" in text:
        return False
    idx = text.find(STATE_REFRESH_SIG)
    if idx < 0:
        raise RuntimeError(f"Failed to find refreshSocialPresence in {shard_path}")
    insert_at = idx + len(STATE_REFRESH_SIG)
    hook = "  extern void claw_on_state_refresh(u32);\n  claw_on_state_refresh(var_p0);\n"
    shard_path.write_text(text[:insert_at] + hook + text[insert_at:], encoding="utf-8")
    return True


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("impl_header", type=Path)
    args = parser.parse_args()
    changed = optimize_impl_header(args.impl_header)
    print(f"[optimize-wasm2c] {args.impl_header}: {'patched' if changed else 'already patched'}")
    shards = sorted(args.impl_header.parent.glob("Claw2_*.c"))
    if shards:
        target = next((s for s in shards if STATE_REFRESH_SIG in s.read_text(encoding="utf-8")), None)
        if target is None:
            raise RuntimeError(
                f"Failed to find refreshSocialPresence in any Claw2_*.c shard under {args.impl_header.parent}"
            )
        hooked = hook_state_refresh(target)
        print(f"[optimize-wasm2c] {target}: {'hooked' if hooked else 'already hooked'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
