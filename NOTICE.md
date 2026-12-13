# NOTICE — Licensing and Redistribution

**Short version: you may build and run this port for yourself. You may not
publish the compiled title binary (`eboot.bin` / `PPSA99743.zip`), and no game
data or compiled binary is distributed by this repository.**

This repository combines **GPL-3.0** PS5 runtime/SDK code with `captainclawnet/Claw2`
(`Claw2.wasm` and game assets, which have no OSI-approved license and use original
*Captain Claw* assets). Those terms cannot be combined into a redistributable binary.

## Component License Breakdown

| Component | Origin | Relationship | License |
| --- | --- | --- | --- |
| Port host shims, CMake, build scripts, workflows, docs | This repository (`ps5/src/*.c`, `tools/`, `.github/`) | Original port code | **GPL-3.0** ([LICENSE](LICENSE)) |
| `Claw2.wasm` & game assets | `captainclawnet/Claw2` (fallback: `manoboi888/Claw2`, `manoboi888/claw2-assets-packs`) | Fetched at build time | No OSI-approved license / proprietary game assets |
| PS5 runtime (`libc.c`, `path.c`, `heap.c`, `dirent.c`, `log.c`, `thread.c`, `ps5runtime.h`, `ps5.ld`, `libSceCommonDialog.txt`, `ps5-c++`) | `lowbit/ps5-openrct2@e2d9a82` | **Copied verbatim** | **GPL-3.0** |
| PS5 link wrappers & SDL patches `0001`–`0003` | `lowbit/ps5-openrct2@e2d9a82` | **Lightly edited copies** | **GPL-3.0** / **zlib** |
| Native app CRT, linker script, `ps5-native-tool`, clean-room `libc.prx` builder | `BlackBearRevived/ps5-native-app-boilerplate@3aa44e2c` | Fetched at build time (`ps5/native/`) | **GPL-3.0-or-later** |
| Prebuilt RADV (`radv-local.o`), `libps5platform.a`, Vulkan headers | `manoboi888/PS5_Vulkan-dist` (from `mihawk-99/PS5_Vulkan`, `mihawk-99/PS5_Mesa`, `mihawk-99/PS5_PayloadSDK`) | Fetched at build time & linked | **GPL-3.0-or-later** (`PS5_Vulkan`, `PS5_PayloadSDK`) & **MIT** (`PS5_Mesa`) |
| `ps5-payload-dev/sdk` | `ps5-payload-dev/sdk@611893fc` (`v0.42`) | Fetched at build time & linked | **GPL-3.0** |
| `SDL2` (PS5 port) | `ps5-payload-dev/SDL@ee4c47dc` | Fetched at build time & linked | **zlib** |
| `zlib` (`v1.3.1`) | `madler/zlib` | Fetched at build time (host tools) | **zlib** |
| `wabt` (`wasm2c`) | `WebAssembly/wabt` | Build-time transpiler only | **Apache-2.0** |

## Redistribution Policy

- Public repositories and public forks must remain **source-only** (`port-checks.yml` enforces that no binaries or game assets are committed, and `build-title.yml` skips artifact upload on public repositories).
- You may build `PPSA99743.zip` locally (`bash tools/build-local.sh`) or in a **private fork** via GitHub Actions for **personal, non-commercial use only**.
