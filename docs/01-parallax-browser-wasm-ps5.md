# How `rikleigh/parallax-browser` Implements WebAssembly for the PS5

Source repository analyzed: `https://github.com/rikleigh/parallax-browser` (cloned to `/tmp/ps5-research/parallax-browser`).

---

## 1. High-Level Architecture

`parallax-browser` is a WPE WebKit (`15486a0178`, `PORT=WPE`) homebrew browser for jailbroken PS5 consoles (tested on firmware `13.60`), cross-compiled with `ps5-payload-sdk` (`prospero-clang`, Clang/LLVM 18, target `x86_64-sie-ps5`).

Because PS5 titles (`eboot.bin`) and `elfldr` payloads have different kernel/MMU privileges, `parallax-browser` splits execution across two processes (with an optional single-process mode):

1. **Title Process (`PPSA99207` — `UIProcess`, `port/webkit/apps/title/ps5browser.c`)**:
   - Runs as a normal PS5 homebrew title from `/data/homebrew/PPSA99207/`.
   - Hosts the WPE platform backend (`wpe-ps5/`), GPU compositing (ANGLE Vulkan over RADV / Mesa, or previously `ps5-opengl` EGL), `libSceAudioOut` audio output, DualSense input (`libScePad`), and `libSceImeDialog` on-screen keyboard.
   - **Critical PS5 Constraint (`0030-ps5-jit.patch`)**: A PS5 title (`eboot.bin`) **can map RWX memory, but faults when executing it**. Therefore, the title process itself must never run the JavaScriptCore (JSC) / WebAssembly JIT.
2. **Child Payload (`ps5wk-child.elf` — `WebProcess` & `NetworkProcess`, `port/webkit/apps/child/ps5wk-child.cpp`)**:
   - Launched by the title via the local `elfldr` daemon (port `9021`) using a reversed rendezvous protocol (`wpe-ps5/PS5LaunchProtocol.h`).
   - `elfldr` maps payload text segments as RWE and allows executing JIT-compiled RWX pages.
   - Runs JavaScriptCore with **Baseline JIT, DFG JIT, FTL JIT, YARR JIT, and WebAssembly (IPInt + BBQ JIT + OMG JIT)** enabled, with ~8 GiB of flexible memory.

> Note: Since `2026-11-25`, `parallax-browser` can also run the first `WebProcess` inside the title process for higher CPU priority (at the cost of no process isolation), controlled by Settings ("Pages in the browser process"), while `Safer browsing` (`/data/ps5webkit/safer-browsing`) disables JIT, WebAssembly, WebGL, and WebGPU and forces separate-process execution.

---

## 2. Platform Identity: FreeBSD Userland, Not `PLATFORM(PLAYSTATION)`

Even though `prospero-clang` (`x86_64-sie-ps5`) predefines `__SCE__` and `__PROSPERO__`, it also predefines `__FreeBSD__=9`, `__ELF__`, and `__unix__`.

- Upstream WebKit's `PLATFORM(PLAYSTATION)` targets Sony's proprietary SDK (`memory-extra`, `libtestwrappers`, etc.).
- `parallax-browser` defines `PS5_PAYLOAD_SDK=1` (`spikes/04-jsc/NOTES.md`, `0002-ps5-payload-sdk-is-FreeBSD-not-PLATFORM-PLAYSTATION.patch`) so WTF, JSC, and `bmalloc`/`libpas` take **`OS(FREEBSD)`** code paths instead of `PLATFORM(PLAYSTATION)`, while keeping `__SCE__` intact so SDK headers still provide 16-bit `wchar_t` and `PAGE_SHIFT=14` (**16 KiB pages**).
- `WTF::CeilingOnPageSize` is patched from 4 KiB to **16 KiB** (`0002-ps5-payload-sdk-is-FreeBSD-not-PLATFORM-PLAYSTATION.patch`) so `WTF::pageSize()`, `g_wtfConfig`, and `MarkedBlock` match the PS5's 16 KiB page size.

---

## 3. WebAssembly Build Configuration (`port/webkit/build.sh`)

In `port/webkit/build.sh`:

```cmake
-DPORT=WPE
-DENABLE_JIT=ON
-DENABLE_DFG_JIT=ON
-DENABLE_FTL_JIT=ON
-DENABLE_C_LOOP=OFF
-DENABLE_WEBASSEMBLY=ON
-DENABLE_WEBASSEMBLY_BBQJIT=ON
-DENABLE_WEBASSEMBLY_OMGJIT=ON
```

When `JIT=0` is passed to `build.sh`, all JIT tiers and WebAssembly JITs are disabled (falling back to JSC's assembly LLInt / WebAssembly IPInt in-place interpreter, as validated in `spikes/04-jsc/`).

At runtime (`0030-ps5-jit.patch`, `Source/JavaScriptCore/runtime/Options.cpp`):
- `Options::useJIT()` defaults to `false` on `PS5_PAYLOAD_SDK` (safety guard so the title process never accidentally JITs).
- `Options::useWasm()` and `Options::useWasmFastMemory()` default to `false`.
- `ps5wk-child.cpp` / `PS5Main.cpp` explicitly opt in via `JSC_useJIT=true` and `JSC_useWasm=true` (and `PS5WK_JIT` / `PS5WK_WASM=0` environment knobs in `child.env`).

---

## 4. JIT Executable Memory & Threading (`0030-ps5-jit.patch`, `0035-ps5-profiling.patch`)

- **Executable Pool Size (`Source/JavaScriptCore/jit/ExecutableAllocator.cpp`)**:
  - Upstream x86-64 reserves 1 GiB of executable virtual memory.
  - On PS5, **every 2 MiB of `mmap` reservation consumes 1 CPU page table** out of a **system-wide pool of 8192 page tables** (`0129-ps5-wasm-fast-and-growable-memories-in-reserved-ranges.patch`). A 1 GiB reservation would consume ~512 page tables just for one process.
  - Therefore, `parallax-browser` reduces `fixedExecutableMemoryPoolSize` to **`128 * MB`** (`128 MiB`, overridable via `JSC_jitMemoryReservationSize`).
- **Thread Stacks (`Source/WTF/wtf/Threading.cpp`)**:
  - PS5 `libkernel` / libc defaults to 64 KiB thread stacks. DFG/FTL/OMG compiler threads need more, so `ThreadType::Compiler` is explicitly given **`2 * MB`**.
- **Signal Handlers (`Source/WTF/wtf/threads/Signals.cpp`)**:
  - `SA_ONSTACK` is added to `sigaction` flags so fault handlers (including Wasm bounds/trap handlers and GC thread suspension via `SIGUSR1`) run on the alternate signal stack.

---

## 5. WebAssembly Memory Management on PS5 (`0099`, `0118`, `0127`, `0129`, `0130`, `0145`)

WebAssembly linear memories normally rely on 4 GiB+ virtual address reservations (`PROT_NONE`) + `mprotect` lazy commit + `SIGSEGV` guard pages ("fast memory"). `parallax-browser` had to heavily customize this for PS5's FreeBSD-derived kernel:

1. **Page Table Budget & `MAP_GUARD` Absence (`0129-ps5-wasm-fast-and-growable-memories-in-reserved-ranges.patch`)**:
   - On PS5 firmware 13.60, `mmap(..., PROT_NONE, MAP_ANON)` still allocates CPU page tables (1 per 2 MiB out of 8192 console-wide), and `MAP_GUARD` is rejected.
   - Furthermore, `mprotect()` over a reserved range returns `0` without actually committing backing pages.
   - **Solution**: `BufferMemoryHandle.cpp` uses `libkernel`'s **`sceKernelReserveVirtualRange(&address, bytes, 0, 2 MiB)`** (which costs **0** page tables, even for 10 GiB) at hint `0x8000000000` (away from low addresses), and commits grown pages using **`mmap(address, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_FIXED, -1, 0)`**, releasing with `sceKernelMunmap()`.
2. **2 GiB Cap (`0118-ps5-wasm-memory-2gib-cap.patch`)**:
   - Caps WebAssembly memory growth to fit within PS5 process memory limits.
3. **Top-of-Address-Space Fast Memory (`0127`, `0129`, `0130`)**:
   - On PS5, userland address space ends at **`0xFC00000000`**. Anything at or above `0xFC00000000` is unmappable and triggers `SIGSEGV` on access.
   - `BufferMemoryManager::ps5TryAllocateTopSlot()` places a WebAssembly memory ending right at `0xFC00000000`, using the kernel's own unmapped hole above it as the implicit 4 GiB redzone for `MemoryMode::Signaling` (zero-cost bounds-check elimination without wasting page tables).
4. **Multi-threaded WebAssembly (`SharedArrayBuffer` + Atomics)**:
   - Supported via `libkernel` `_umtx_op` futexes (`OS(FREEBSD)` path in WTF/bmalloc) and shared Wasm memory (`0127`, `0145-ps5-jsc-shared-wasm-memory-outside-gc-accounting.patch`).

---

## 6. Graphics, Audio, and DualSense Integration

- **WebGL 1 & 2 / WebGPU**: Executed in a GPU service inside the title process using **ANGLE (Vulkan backend)** and **Dawn** on top of **Mesa RADV** (`port/deps/radv/`, `port/webkit/README.md`).
- **Web Audio**: `AudioContext` runs in the `WebProcess`, streaming PCM through a custom GStreamer sink (`ps5audiosink`) to the title process, which outputs via `libSceAudioOut`.
- **DualSense (`libScePad`)**: Exposed to web pages via the W3C **Gamepad API** (including rumble) plus a **Gamepad Mode** (hold `Triangle` to enter, `Options` to exit) that maps DualSense buttons/sticks to keyboard & mouse events.

---

## 7. Key Takeaway for Porting a Single WebAssembly Game (`Claw2`)

`parallax-browser` proves two crucial facts about PS5 homebrew:
1. Running a **full WebKit + JSC JIT + ANGLE + RADV** stack requires ~30 cross-compiled libraries, a split `UIProcess` + `elfldr`-spawned `WebProcess` (because **titles fault on RWX JIT execution**), and deep kernel/MMU workarounds.
2. For a **single known WebAssembly game** (`Claw2`) packaged as a **standalone native PS5 title (`eboot.bin`) without a browser**, embedding a JIT-based Wasm runtime inside `eboot.bin` will **fault on RWX execution**. Instead, **AOT-transpiling `.wasm` to C (`wasm2c`)** and compiling it as native x86-64 machine code inside `eboot.bin` completely avoids RWX/JIT restrictions and runs at full native CPU speed.
