#!/usr/bin/env bash
# Port wrapper: rebuild clean-room libc.prx twice from fetched ps5/native/ manifests
# and install only the byte-identical recorded artifact into ps5/build/native/libc.prx.
set -euo pipefail

ps5=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
native="$ps5/native"
out=${PS5_NATIVE_BUILD_DIR:-"$ps5/build/native"}
expected_raw="8ee6e124993e1af26420cb455890fd002f5d6c7e78883c860ce45734e7d002bb"
expected_signed="e6ff45d16adf687855cc3b33b0c8a4132b6504360b221e0a34c7e99fb3ba0036"
manifest="$native/runtime/libc.prx.sha256"
force=0
if [[ ${1:-} == "--force" ]]; then
    force=1
elif [[ $# -ne 0 ]]; then
    echo "usage: ${0##*/} [--force]" >&2
    exit 2
fi

grep -Fxq "$expected_signed *libc.prx" "$manifest" || {
    echo "runtime checksum manifest does not match the release digest" >&2
    exit 2
}

bash "$ps5/tools/build-native-tools.sh"

libc_out="$out/libc.prx"
if (( ! force )) && [[ -f $libc_out ]] &&
    [[ ! $out/libc-builder -nt $libc_out ]] &&
    [[ ! $out/ps5-native-tool -nt $libc_out ]] &&
    [[ ! $native/runtime/api-surface.txt -nt $libc_out ]] &&
    [[ ! $native/runtime/imports.txt -nt $libc_out ]] &&
    [[ ! $manifest -nt $libc_out ]] &&
    printf '%s  %s\n' "$expected_signed" "$libc_out" | sha256sum --check --strict >/dev/null 2>&1; then
    exit 0
fi

work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

for copy in a b; do
    "$out/libc-builder" "$native/runtime/api-surface.txt" \
        "$native/runtime/imports.txt" "$work/libc-$copy.raw.elf"
done
cmp --silent "$work/libc-a.raw.elf" "$work/libc-b.raw.elf"
raw_hash=$(sha256sum "$work/libc-a.raw.elf" | cut -d ' ' -f 1)
[[ $raw_hash == "$expected_raw" ]] || {
    echo "raw runtime hash mismatch: $raw_hash" >&2
    exit 2
}

for copy in a b; do
    "$out/ps5-native-tool" self --sign \
        --in "$work/libc-$copy.raw.elf" --out "$work/libc-$copy.prx"
done
cmp --silent "$work/libc-a.prx" "$work/libc-b.prx"
signed_hash=$(sha256sum "$work/libc-a.prx" | cut -d ' ' -f 1)
[[ $signed_hash == "$expected_signed" ]] || {
    echo "signed runtime hash mismatch: $signed_hash" >&2
    exit 2
}
[[ $(stat -c %s "$work/libc-a.prx") == 1284674 ]] || {
    echo "signed runtime size mismatch" >&2
    exit 2
}

for artifact in "$work/libc-a.raw.elf" "$work/libc-a.prx"; do
    grep -aFq BlackBearReloaded "$artifact" || {
        echo "generated runtime is missing its attribution marker" >&2
        exit 2
    }
    for forbidden in W:/Build J013 Prospero_Release sys/internal; do
        if grep -aFq "$forbidden" "$artifact"; then
            echo "generated runtime contains forbidden text: $forbidden" >&2
            exit 2
        fi
    done
done

mkdir -p "$out"
cp "$work/libc-a.prx" "$libc_out"
printf '%s  %s\n' "$expected_signed" "$libc_out" | sha256sum --check --strict
printf 'Rebuilt clean-room runtime.\nRaw SHA-256:    %s\nSigned SHA-256: %s\n' \
    "$raw_hash" "$signed_hash"
