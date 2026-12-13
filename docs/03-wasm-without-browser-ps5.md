# Running WebAssembly Without a Browser — Best Solution for PS5

## 1. Standalone WebAssembly Runtimes Evaluated

To run a WebAssembly module (`Claw2.wasm`) as a native PS5 homebrew title (`eboot.bin`) without a browser, we evaluated five approaches against PS5 title constraints:

| Approach | Execution Model | RWX / JIT Needed? | Language / Build Integration | Emscripten `invoke_*` & `ASM_CONSTS` Support | PS5 Title Suitability |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **`wasm2c` (WABT)** | AOT transpiles `.wasm` → portable C, compiled by Clang (`-O2`/`-O3`) to native x86-64 | **No** (pure native `.text`) | Pure C11 + `wasm-rt`; compiles directly with `ps5-cc` / `prospero-lld` | Native C host functions in `env` + `setjmp`/`longjmp` for `invoke_*` | **Best** — native speed, zero JIT/RWX issues |
| **WAMR (AOT / `wamrc`)** | AOT compiles `.wasm` → `.aot` x86-64 binary, loaded by C runtime | **Yes / Risky** (`mmap` `PROT_EXEC` for loaded `.aot` code in a title) | CMake C library + host `wamrc` (needs LLVM) | Requires manual native registration of all 347 imports | Good on `elfldr` payloads, risky in `eboot.bin` titles |
| **WAMR (Interpreter)** | Bytecode interpreter in C | **No** | CMake C library | Requires manual native registration of all 347 imports | 5–20x slower than native; tight CPU budget for 60fps |
| **Wasm3** | Pure C99 threaded interpreter | **No** | Single C directory | Requires manual native registration of all 347 imports | Slower than native; C++ EH (`invoke_*`) is awkward |
| **Wasmtime / Wasmer** | Rust JIT / Cranelift / LLVM | **Yes** (JIT) / Heavy | Rust toolchain targeting `x86_64-sie-ps5` | Heavy FFI | Poor fit for `ps5-payload-sdk` + `eboot.bin` |
| **WPE WebKit / JSC** | Full browser engine (`parallax-browser`) | **Yes** (requires `elfldr` child process) | ~30 libraries + custom WebKit | Handled by JS, but IS a browser | Explicitly excluded (not browserless) |

---

## 2. Why PS5 Titles Strongly Favor `wasm2c`

From our analysis of `rikleigh/parallax-browser` (`0030-ps5-jit.patch`) and `manoboi888/fallout2-ce-ps5` (`ps5-link`, `ps5-native-tool`):

1. **PS5 Titles Cannot Execute RWX / Dynamic JIT Code**:
   - As documented in `parallax-browser` (`0030-ps5-jit.patch`), a PS5 title (`eboot.bin`) faults when executing RWX memory. Only `elfldr` payloads can execute JIT pages.
   - `wasm2c` transpiles `Claw2.wasm` into static C source files (`Claw2.c` / `Claw2.h`), which `clang-18 -target x86_64-sie-ps5 -O2` compiles into normal read-execute `.text` inside `eboot.bin`.
2. **No `mprotect` / Page-Table / 4 GiB Virtual Reservation Hassles**:
   - `wasm2c` supports bounds-checked linear memory on top of a standard `calloc`/`realloc` (or `mmap`) buffer — avoiding PS5's 8192 console-wide page table limit and `MAP_GUARD` absence.
3. **Clean Handling of Emscripten `invoke_*` and C++ Exceptions**:
   - `Claw2.wasm` uses Emscripten's legacy JS-style C++ exception / `setjmp`/`longjmp` lowering (`env.invoke_v`, `env.invoke_ii`, ..., `env.__cxa_throw`, `env.__cxa_find_matching_catch_*`, `env.__resumeException`, `env.setThrew`).
   - Because `wasm2c` compiles Wasm functions to **normal C functions** and uses `wasm-rt` `setjmp`/`longjmp` traps, we can implement `env.invoke_*` directly in C using a `setjmp`/`longjmp` exception stack + `w2c_Claw2___indirect_function_table` dispatch! Every `invoke_*` call simply pushes a `jmp_buf`, calls the indirect function table entry, and if `__cxa_throw` / `__resumeException` fires, `longjmp`s back and sets `setThrew(1, ptr)`.
4. **Trivial Host Shim Integration (`env.*`, `wasi_snapshot_preview1.*`, `ASM_CONSTS`)**:
   - All 347 imports in `Claw2.wasm` become typed C function prototypes in `Claw2.h`. The compiler (`clang-18`) statically verifies every single host shim signature at link time!
   - Emscripten's `emscripten_asm_const_int` / `emscripten_asm_const_ptr` / `emscripten_asm_const_double` pass the exact `ASM_CONSTS` ID (the byte offset of the format/code string in Wasm linear memory), which our C host shim can switch on directly!

---

## 3. Recommended Pipeline for `Claw2` on PS5

```text
web/Claw2.wasm
      │
      ▼  wasm2c (WABT) --module-name=Claw2
Claw2.c + Claw2.h (split into N C files via --num-outputs=8 for fast parallel compile)
      │
      ├──► ps5_host/wasm_rt_ps5.c      (wasm-rt memory/table/trap runtime)
      ├──► ps5_host/emscripten_eh.c    (invoke_* + __cxa_throw / __cxa_* via setjmp/longjmp)
      ├──► ps5_host/wasi_posix.c       (wasi_snapshot_preview1.* + __syscall_* -> /app0 & /download0|/data)
      ├──► ps5_host/sdl_gl_shim.c      (emscripten_webgl_* + emscripten_gl* + clawRenderPalette/Text -> SDL2 VideoOut)
      ├──► ps5_host/audio_shim.c       (SDL3 WebAudio ASM_CONSTS -> SDL2 Audio / libSceAudioOut)
      ├──► ps5_host/input_shim.c       (SDL2 GameController / DualSense -> Emscripten Gamepad & Keyboard events)
      └──► ps5_host/claw_assets.c      (clawRequestLevel / clawRequestLanguage / clawSync -> pre-packaged local assets)
      │
      ▼  ps5-cc / ps5-link / ps5-native-tool (from ps5-payload-sdk + ps5-native-app-boilerplate)
PPSAxxxxx/eboot.bin + sce_module/libc.prx + sce_sys/{param.json,icon0.png} + assets/
```
