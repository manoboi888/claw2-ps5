#!/usr/bin/env bash
# Builds what tools/ps5-link adds to every PS5 link: the CRT (fetched native/app_crt.cpp),
# libps5runtime.a from src/runtime, and the system module stubs a game title may import (the SDK's,
# without the modules a game process does not load: anything bound to them would be null, so it
# should fail to link instead; plus stubs made from src/runtime/stubs for modules the SDK lacks).
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
native="$root/native"
sdk="${PS5_PAYLOAD_SDK:-$root/.deps/ps5-payload-sdk}"
prefix="$root/.deps/ps5"
build="$root/build/runtime"
ar=$(command -v llvm-ar-18 2>/dev/null || command -v llvm-ar)
mkdir -p "$prefix/lib" "$prefix/stubs" "$build"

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

# Outputs are replaced only when they change, so the game relinks only then.
install_if_changed() {
    if [[ -e $2 ]] && cmp -s "$1" "$2"; then rm -f "$1"; else mv "$1" "$2"; fi
}

for stub in "$sdk"/target/lib/*.so; do
    base=${stub##*/}
    case $base in
    libScePosixForWebKit.so | libkernel_sys.so | libkernel_web.so | libmonosgen-2.0.so) ;;
    *)
        if [[ ! -e $prefix/stubs/$base ]] || ! cmp -s "$stub" "$prefix/stubs/$base"; then
            cp "$stub" "$prefix/stubs/$base"
        fi
        ;;
    esac
done

# Modules the SDK has no stubs for: src/runtime/stubs/<module>.txt lists the functions used.
for list in "$root"/src/runtime/stubs/*.txt; do
    module=$(basename "$list" .txt)
    if is_stale "$prefix/stubs/$module.so" "$list" "$root/tools/ps5-cc"; then
        sed 's/.*/void &(void) {}/' "$list" >"$build/$module.c"
        "$root/tools/ps5-cc" -c "$build/$module.c" -o "$build/$module.o"
        "$sdk/bin/prospero-lld" --shared -soname "$module.prx" \
            -o "$build/$module.so" "$build/$module.o"
        install_if_changed "$build/$module.so" "$prefix/stubs/$module.so"
    fi
done

if is_stale "$prefix/lib/ps5-crt.o" "$native/app_crt.cpp" "$root/tools/ps5-c++"; then
    "$root/tools/ps5-c++" -std=c++20 -O2 -fno-exceptions -fno-rtti \
        -c "$native/app_crt.cpp" -o "$build/ps5-crt.o"
    install_if_changed "$build/ps5-crt.o" "$prefix/lib/ps5-crt.o"
fi

objects=()
pids=()
rebuilt=0
for source in "$root"/src/runtime/*.c; do
    object="$build/$(basename "$source" .c).o"
    objects+=("$object")
    if is_stale "$object" "$source" "$root/src/runtime/ps5runtime.h" "$root/tools/ps5-cc"; then
        "$root/tools/ps5-cc" -std=gnu11 -O2 -Wall -Wextra -ffunction-sections -fdata-sections \
            -c "$source" -o "$object" &
        pids+=($!)
        rebuilt=1
    fi
done
for pid in "${pids[@]+"${pids[@]}"}"; do
    wait "$pid"
done

if (( rebuilt )) || is_stale "$prefix/lib/libps5runtime.a" "${objects[@]}"; then
    rm -f "$build/libps5runtime.a"
    "$ar" rcsD "$build/libps5runtime.a" "${objects[@]}"
    install_if_changed "$build/libps5runtime.a" "$prefix/lib/libps5runtime.a"
fi
