#!/usr/bin/env bash
# Port wrapper: build libc-builder and ps5-native-tool from fetched ps5/native/ sources
# into ps5/build/native/ without requiring an external boilerplate repository layout.
set -euo pipefail

ps5=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
native="$ps5/native"
out=${PS5_NATIVE_BUILD_DIR:-"$ps5/build/native"}
zlib_src="$ps5/.deps/src/zlib"

[[ -f $native/libc_builder.cpp && -f $native/native_app_builder.cpp ]] || {
    echo "Missing fetched native tooling in $native; run tools/pins.sh fetch first." >&2
    exit 1
}

cxx=${HOST_CXX:-${CXX:-$(command -v clang++ || command -v clang++-18 || command -v g++ || command -v c++ || true)}}
cc=${HOST_CC:-${CC:-$(command -v clang || command -v clang-18 || command -v gcc || command -v cc || true)}}
ar=${HOST_AR:-$(command -v llvm-ar || command -v llvm-ar-18 || command -v ar || true)}
[[ -n $cxx ]] || { echo "a host C++20 compiler (clang++ or g++) is required" >&2; exit 2; }

is_stale() {
    local target=$1
    shift
    [[ ! -e $target ]] && return 0
    local dep
    for dep in "$@"; do
        [[ -e $dep && $dep -nt $target ]] && return 0
    done
    return 1
}

mkdir -p "$out"

zlib_cflags=()
zlib_libs=(-lz)
zlib_deps=()
if [[ -f $zlib_src/zlib.h ]]; then
    [[ -n $cc && -n $ar ]] || { echo "a host C compiler and archiver are required to build host zlib" >&2; exit 2; }
    zlib_out="$out/zlib"
    mkdir -p "$zlib_out"
    if [[ -f $zlib_src/zconf.h ]]; then
        zconf_src="$zlib_src/zconf.h"
    elif [[ -f $zlib_src/zconf.h.included ]]; then
        zconf_src="$zlib_src/zconf.h.included"
    else
        zconf_src="$zlib_src/zconf.h.in"
    fi
    if [[ ! -f $zlib_out/zconf.h ]] || ! cmp -s "$zconf_src" "$zlib_out/zconf.h"; then
        cp "$zconf_src" "$zlib_out/zconf.h"
    fi

    zlib_objs=()
    zlib_pids=()
    zlib_rebuilt=0
    for src_name in adler32.c crc32.c inffast.c inflate.c inftrees.c zutil.c; do
        src="$zlib_src/$src_name"
        obj="$zlib_out/${src_name%.c}.o"
        zlib_objs+=("$obj")
        if is_stale "$obj" "$src" "$zlib_src/zlib.h" "$zlib_out/zconf.h"; then
            "$cc" -O2 -I"$zlib_out" -I"$zlib_src" -c "$src" -o "$obj" &
            zlib_pids+=($!)
            zlib_rebuilt=1
        fi
    done
    for pid in "${zlib_pids[@]+"${zlib_pids[@]}"}"; do
        wait "$pid"
    done
    if (( zlib_rebuilt )) || is_stale "$zlib_out/libz.a" "${zlib_objs[@]}"; then
        rm -f "$zlib_out/libz.a"
        "$ar" rcs "$zlib_out/libz.a" "${zlib_objs[@]}"
    fi
    zlib_cflags=("-I$zlib_out" "-I$zlib_src")
    zlib_libs=("$zlib_out/libz.a")
    zlib_deps=("$zlib_out/libz.a")
fi

pids=()
if is_stale "$out/libc-builder" "$native/libc_builder.cpp" "$native/hash.hpp"; then
    "$cxx" -std=c++20 -O2 -Wall -Wextra -Werror \
        "$native/libc_builder.cpp" -o "$out/libc-builder" &
    pids+=($!)
fi

if is_stale "$out/ps5-native-tool" \
    "$native/native_app_builder.cpp" "$native/self_container.cpp" "$native/self_container.hpp" \
    "$native/elf_object.cpp" "$native/elf_object.hpp" \
    "$native/sce_module_writer.cpp" "$native/sce_module_writer.hpp" \
    "$native/hash.hpp" "${zlib_deps[@]+"${zlib_deps[@]}"}"; then
    "$cxx" -std=c++20 -O2 -Wall -Wextra -Werror \
        "${zlib_cflags[@]+"${zlib_cflags[@]}"}" \
        "$native/native_app_builder.cpp" "$native/self_container.cpp" \
        "$native/elf_object.cpp" "$native/sce_module_writer.cpp" \
        "${zlib_libs[@]}" -o "$out/ps5-native-tool" &
    pids+=($!)
fi

for pid in "${pids[@]+"${pids[@]}"}"; do
    wait "$pid"
done
