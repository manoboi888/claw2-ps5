#!/usr/bin/env bash
# Build RADV (Mesa 26.2 with the PS5 winsys, mpereiraesaa/PS5_Mesa) as a
# localized static object (.deps/ps5/lib/radv-local.o) + Vulkan headers.
set -euo pipefail

PS5_DIR=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
DEPS="$PS5_DIR/.deps"
SRC_DIR="$DEPS/src"
MESA_GIT="$SRC_DIR/PS5_Mesa"
MESA_REV="01d70579b8d410d6a482e36c6f184798ae4c83ad"
SDK="${PS5_PAYLOAD_SDK:-$DEPS/ps5-payload-sdk}"
PREFIX="$DEPS/ps5"
export PATH="$SDK/bin:$PATH"

W="$PS5_DIR/build/radv-ps5"
SRC="$W/src"
CLC="$W/clc-build"
BLD="$W/build"

if [[ ${1:-} == --clean ]]; then
    rm -rf "$W"
fi
mkdir -p "$W" "$PREFIX/lib" "$PREFIX/include"

if [[ ! -d "$MESA_GIT/.git" ]]; then
    echo "==> Cloning mpereiraesaa/PS5_Mesa..."
    git clone https://github.com/mpereiraesaa/PS5_Mesa.git "$MESA_GIT"
fi
if ! git -C "$MESA_GIT" cat-file -e "${MESA_REV}^{commit}" 2>/dev/null; then
    git -C "$MESA_GIT" fetch origin
fi

STAMP="$MESA_REV-$(cat "$PS5_DIR"/patches/radv/*.patch 2>/dev/null | sha256sum | cut -c1-12)"
if [[ ! -f "$SRC/.revision" || $(<"$SRC/.revision") != "$STAMP" ]]; then
    echo "==> Extracting PS5_Mesa $MESA_REV..."
    rm -rf "$SRC" "$BLD"
    mkdir -p "$SRC"
    git -C "$MESA_GIT" archive "$MESA_REV" | tar -x -C "$SRC"
    for p in "$PS5_DIR"/patches/radv/*.patch; do
        [[ -f "$p" ]] || continue
        echo "==> Applying RADV patch $(basename "$p")..."
        patch -d "$SRC" -p1 < "$p"
    done
    echo "$STAMP" > "$SRC/.revision"
fi

# 1. Host tools: mesa_clc and vtn_bindgen2
if [[ ! -x "$CLC/src/compiler/clc/mesa_clc" || ! -x "$CLC/src/compiler/spirv/vtn_bindgen2" ]]; then
    echo "==> Building host mesa_clc & vtn_bindgen2..."
    if [[ ! -f "$CLC/build.ninja" ]]; then
        CC=clang-18 CXX=clang++-18 \
        PKG_CONFIG_PATH="/usr/lib/llvm-18/lib/pkgconfig:/usr/share/pkgconfig:/usr/lib/x86_64-linux-gnu/pkgconfig:/usr/lib/aarch64-linux-gnu/pkgconfig" \
        meson setup "$CLC" "$SRC" \
            -Dbuildtype=release -Dmesa-clc=enabled -Dinstall-mesa-clc=true \
            -Dgallium-drivers= -Dvulkan-drivers= -Dplatforms= \
            -Dglx=disabled -Degl=disabled -Dgbm=disabled \
            -Dopengl=false -Dgles1=disabled -Dgles2=disabled \
            -Dllvm=enabled -Dshared-llvm=enabled \
            -Dbuild-tests=false -Dvalgrind=disabled -Dlibunwind=disabled \
            -Dzstd=disabled -Dxmlconfig=disabled -Dtools=
    fi
    ninja -C "$CLC" src/compiler/clc/mesa_clc src/compiler/spirv/vtn_bindgen2
fi

mkdir -p "$W/clc-bin"
ln -sf "$CLC/src/compiler/clc/mesa_clc" "$CLC/src/compiler/spirv/vtn_bindgen2" "$W/clc-bin/"
export PATH="$W/clc-bin:$PATH"

# 2. Cross-compile RADV static archive for PS5
cat > "$W/cross.ini" <<INI
[binaries]
c = '$PS5_DIR/tools/ps5-cc'
cpp = '$PS5_DIR/tools/ps5-c++'
ar = 'llvm-ar-18'
strip = 'llvm-strip-18'
pkg-config = 'true'

[host_machine]
system = 'freebsd'
cpu_family = 'x86_64'
cpu = 'x86_64'
endian = 'little'

[built-in options]
default_library = 'static'
c_args = ['-ffunction-sections', '-fdata-sections', '-D__PROSPERO__', '-UHAVE_QSORT_S', '-DHAVE_BSD_QSORT_R']
cpp_args = ['-ffunction-sections', '-fdata-sections', '-D__PROSPERO__', '-UHAVE_QSORT_S', '-DHAVE_BSD_QSORT_R']

[properties]
needs_exe_wrapper = true
INI

if [[ ! -f "$BLD/build.ninja" ]]; then
    echo "==> Configuring RADV for PS5..."
    meson setup "$BLD" "$SRC" --cross-file "$W/cross.ini" \
        -Dvulkan-drivers=amd -Dgallium-drivers= -Dplatforms= -Dradv-winsys=ps5 \
        -Dllvm=disabled -Damd-use-llvm=false -Dvideo-codecs= \
        -Dbuildtype=debugoptimized -Db_ndebug=true \
        -Dglx=disabled -Degl=disabled -Dgbm=disabled -Dopengl=false -Dgles1=disabled -Dgles2=disabled \
        -Dvalgrind=disabled -Dlibunwind=disabled -Dzstd=disabled -Dzlib=enabled --force-fallback-for=zlib \
        -Dexpat=disabled -Dxmlconfig=disabled -Dshader-cache=enabled -Dbuild-tests=false -Dvulkan-layers= -Dtools= \
        -Dmesa-clc=system -Dradv-build-id="$MESA_REV"
fi

echo "==> Building libvulkan_radeon.a..."
ninja -C "$BLD" src/amd/vulkan/libvulkan_radeon.a

# 3. Localize into radv-local.o (null weak dispatch symbols, keep only ICD entrypoints global)
A="$BLD/src/amd/vulkan/libvulkan_radeon.a"
OUT_OBJ="$PREFIX/lib/radv-local.o"
if [[ ! -f "$OUT_OBJ" || "$A" -nt "$OUT_OBJ" ]]; then
    echo "==> Packing $OUT_OBJ..."
    ld.lld-18 -m elf_x86_64 -r --whole-archive "$A" -o "$W/radv-whole.o"
    llvm-nm-18 -u "$W/radv-whole.o" | awk '$1 == "w" { print ".globl " $2 "\n.set " $2 ", 0" }' > "$W/weak0.s"
    "$PS5_DIR/tools/ps5-cc" -c "$W/weak0.s" -o "$W/weak0.o"
    ld.lld-18 -m elf_x86_64 -r "$W/radv-whole.o" "$W/weak0.o" -o "$W/radv-whole2.o"
    printf '%s\n' vk_icdGetInstanceProcAddr vk_icdNegotiateLoaderICDInterfaceVersion vk_icdGetPhysicalDeviceProcAddr > "$W/keep.txt"
    llvm-objcopy-18 --strip-debug --keep-global-symbols="$W/keep.txt" "$W/radv-whole2.o" "$OUT_OBJ"
    rm -f "$W/radv-whole.o" "$W/radv-whole2.o"
fi

rm -rf "$PREFIX/include/vulkan" "$PREFIX/include/vk_video"
cp -r "$SRC/include/vulkan" "$PREFIX/include/vulkan"
cp -r "$SRC/include/vk_video" "$PREFIX/include/vk_video"
echo "==> RADV ready: $OUT_OBJ"
ls -lh "$OUT_OBJ"
