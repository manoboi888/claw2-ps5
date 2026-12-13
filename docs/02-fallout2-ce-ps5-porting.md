# How `manoboi888/fallout2-ce-ps5` Ports a Windows Game to the PS5

Source repository analyzed: `https://github.com/manoboi888/fallout2-ce-ps5` (cloned to `/tmp/ps5-research/fallout2-ce-ps5`).

---

## 1. Overview & Architecture

`manoboi888/fallout2-ce-ps5` ports `fallout2-ce` (Fallout 2 Community Edition, originally a Windows/cross-platform C++ SDL2 game) to a **standalone native PS5 homebrew title (`PPSA99742`)** using a reproducible patch series (`patches/0001`–`0024`) and a Dockerized Ubuntu 24.04 cross-compilation environment.

Key design choices:
- **Zero Sony proprietary SDK**: Everything is built from public open-source upstreams pinned in `deps/pins.json`.
- **Software rendering into VideoOut**: Uses SDL2's PS5 video backend (`ABGR8888` framebuffer via `libSceVideoOut`), with no GPU/shader pipeline needed.
- **Native PS5 Title (`eboot.bin` FSELF) + Clean-room `libc.prx`**: Rather than running as a raw `elfldr` payload, it links as a PS5 PIE module and converts it to a signed FSELF (`eboot.bin`) packaged with `sce_sys/param.json`, `sce_sys/icon0.png`, and `sce_module/libc.prx`.

---

## 2. Toolchain & Docker Build Environment

Defined in `Dockerfile`, `deps/apt-packages.txt`, `deps/pins.json`, and `tools/build.sh`:

- **Base Container**: `ubuntu:24.04` (non-root `builder` user, `WORKDIR /work`).
- **Host Compilers & Tools**: Clang/LLVM 18 (`clang-18`, `clang++-18`, `lld-18`, `libclang-rt-18-dev`), `cmake`, `ninja`, `python3`, `git`, `zip`, `unzip`.
- **PS5 Payload SDK**: `ps5-payload-dev/sdk` pinned to commit `611893fc25ef3e138f5bc2c90d829d8b58174cd2` (v0.42-derived, **explicitly not stock v0.50**), plus `v0.42/ps5-payload-sdk.zip`.
- **Native Title Boilerplate (`ps5/native/`)**: Fetched from [`BlackBearRevived/ps5-native-app-boilerplate`](https://github.com/BlackBearRevived/ps5-native-app-boilerplate) (GPL-3.0-or-later). Provides:
  - `app_crt.cpp` (`ps5-crt.o`): Custom C runtime startup (`_start`) for native PS5 titles.
  - `native_app_builder.cpp` (`ps5-native-tool`): Host tool that rewrites the linked ELF into a PS5 native module and signs/packages it into an **FSELF** (`eboot.bin`, `--magic 0x1D3D154F`), and can inspect/extract it to verify integrity.
  - `libc_builder.cpp` (`rebuild-libc.sh`): Deterministically builds the clean-room `sce_module/libc.prx` required by the PS5 dynamic linker.
  - `ps5-pie.ld` / `ps5.ld` & `app-symbols.map`: Linker script and symbol visibility map.
- **Libraries**:
  - `ps5-payload-dev/SDL` (fork at commit `ee4c47dc0d617b3bc8f35108f9956baf228a1322`), patched with `ps5/patches/sdl/0001..0003` (disables `SDL_DYNAMIC_API` for static linking, removes unconditional `libsamplerate`, exposes finished frame hook). Built as static `libSDL2.a` (`-DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_OPENGL=OFF -DSDL_VULKAN=OFF`).
  - `zlib` `v1.3.1` (`libz.a`).

### Compiler & Linker Invocation (`ps5/tools/ps5-cc`, `ps5/tools/ps5-link`, `ps5/cmake/ps5.cmake`)
- **CMake System**: `CMAKE_SYSTEM_NAME=FreeBSD`, `CMAKE_SYSTEM_VERSION=9`, `CMAKE_SYSTEM_PROCESSOR=x86_64`, `PS5=TRUE`.
- **Compile flags**: `-target x86_64-sie-ps5 -fvisibility-nodllstorageclass=default -fPIC -isysroot $sdk -isystem $sdk/target/include -fno-stack-protector -fno-plt -femulated-tls` (plus `-frtti -fexceptions` and `-isystem $sdk/target/include/c++/v1` for C++).
- **Link step (`ps5-link`)**:
  - Links with `$sdk/bin/prospero-lld` using `-T ps5.ld --eh-frame-hdr --gc-sections --no-dependent-libraries --version-script app-symbols.map -e _start`.
  - Wraps (`--wrap=...`) `malloc`, `calloc`, `realloc`, `free`, `posix_memalign`, `memalign`, `aligned_alloc`, `malloc_usable_size`, `pthread_create`, `exit`, `printf`, `vprintf`, `fprintf`, `vfprintf`, `puts`, `putchar`, `fputs`, `fputc`, `fwrite` with `libps5runtime.a` (`heap.c`, `libc.c`, `log.c`, `thread.c`, `dirent.c`, `path.c`).
  - Links `ps5-crt.o`, game objects/archives, `libps5runtime.a`, `libc++.a`, `libc++abi.a`, `libunwind.a`, `libps5platform.a`, `libclang_rt.builtins`, and `--as-needed` system `.so` stubs (`libkernel`, `libSceVideoOut`, `libSceAudioOut`, `libScePad`, `libSceCommonDialog`, `libSceImeDialog`, etc.).
  - Runs `ps5-native-tool link --in pie.elf --out <out> --stub-dir <stubs> --module-sdk 0x02000009 --companion-sdk 0x08050001 --file-name eboot.elf`, and then `ps5-native-tool self --sign --in <out> --out eboot.bin --magic 0x1D3D154F`.

---

## 3. PS5 Runtime Shims (`ps5/src/runtime/`)

Patch `0001-native-software-core.patch` adds a minimal POSIX/C runtime layer (`libps5runtime.a`) tailored to PS5 title sandboxes:
- **`dirent.c`**: Custom `opendir`/`readdir`/`closedir` implementation that works inside the PS5 title sandbox (where stock libc's `opendir` fails).
- **`heap.c`**: Custom allocator wrapping `malloc`/`free`/`realloc`/`posix_memalign` etc.
- **`libc.c` & `path.c`**: Safe stdio/exit wrappers and path translation.
- **`log.c`**: Logs stdout/stderr to kernel/console debug output.
- **`thread.c`**: `pthread_create` wrapper ensuring adequate stack sizes on PS5.

---

## 4. Platform Layer: Video, Audio, Input, and Storage

### Video (`0001`, `0014`, `0020`)
- SDL2's PS5 video driver exposes a single fixed **1920x1080 `ABGR8888`** surface via `libSceVideoOut`.
- `fallout2-ce` renders into a logical software framebuffer (e.g., 960x540 with `scale=2` or 640x480) and SDL2 upscales it with nearest-neighbor sampling to 1920x1080.

### Audio
- Uses SDL2's PS5 `libSceAudioOut` backend transparently via standard SDL2 audio streams/mixer.

### DualSense Controller Input (`0002-dualsense-input.patch`, `0010`–`0017`, `0024`)
- Uses SDL2's `SDL_GameController` API backed by `SDL_ps5joystick.c` (`libScePad`).
- Patch `0002` adds `SDL_PS5JoystickConnected()` to check `pad.connected` accurately.
- Maps DualSense inputs to mouse cursor + keyboard shortcuts:
  - **Left Stick**: Analog mouse movement (with deadzone, acceleration curve, and precision mode).
  - **Right Stick**: Map panning / scrolling.
  - **Cross (`A`) / Circle (`B`)**: Left / Right mouse click (or Back in menus).
  - **Square (`X`) / Triangle (`Y`) / L1 / R1 / Options / Touchpad / D-Pad**: Mapped to game keyboard keys (`Return`, `i`, `c`, `p`, `Escape`, `Space`, Arrow keys) and customizable via `control-override.cfg`.
  - **L2 / R2**: Trigger shortcuts.
- Also supports external USB/Bluetooth keyboard & mouse (`0013`) and `libSceImeDialog` native on-screen text input (`0007`).

### Filesystem, Sandbox, and `/data` Elevation (`0005`, `0018`, `0022`)
- **Case sensitivity**: PS5's filesystem is case-sensitive (unlike Windows). All asset filenames must match exact case.
- **Sandbox paths**:
  - Read-only bundled app directory: `/app0/` (contains `eboot.bin`, `sce_sys/`, `sce_module/`, and bundled game assets).
  - Writable sandbox directory: `/download0/` (persists per title unless `/data` elevation is available).
  - External `/data/<game>/` storage: `ps5::prepareStorage()` probes `/data` (`route=existing` via ShadowMountPlus 1.7beta4+, `route=resident` via Lapy JB Daemon, or `route=none` falling back to `/download0/<game>/` and `/app0/<game>/`).

---

## 5. Packaging & Staging for Real PS5 (`ps5/stage.sh`)

A real PS5 homebrew title folder (installed to `/data/homebrew/<TITLE_ID>/` via FTP or unpacked from `<TITLE_ID>.zip` by etaHEN / ShadowMountPlus / Itemzflow) has the exact structure:

```text
<TITLE_ID>/                     # e.g., PPSA99742/
├── eboot.bin                   # Signed FSELF produced by ps5-native-tool
├── sce_module/
│   └── libc.prx                # Clean-room libc PRX
├── sce_sys/
│   ├── param.json              # Title ID (PPSAxxxxx), contentId (UP9000-PPSAxxxxx_00-...), titleName, etc.
│   └── icon0.png               # 512x512 8-bit RGB PNG (non-interlaced, color_type=2)
└── <game_assets>/              # Game data files (visible as /app0/<game_assets>/ at runtime)
```

`ps5/stage.sh` also runs `ps5-native-tool self --inspect` (`integrity: valid`) and `self --extract` to verify the FSELF is bit-exact with the linked ELF.
