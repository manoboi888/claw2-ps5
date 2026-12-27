# Credits

Every upstream project this port depends on, copies from, adapts, or was designed against, with its pinned revision, license, and exact role.

This file is a development registry and is **not shipped** in the title package. Licensing terms and redistribution restrictions live in [NOTICE.md](NOTICE.md).

## Engine, Assets, and Packaging

| Project | Pin / Source | License | How it is used |
| --- | --- | --- | --- |
| [captainclawnet/Claw2](https://github.com/captainclawnet/Claw2) (Zax37 & contributors) | `8fc880701ded6119a929e75e91cf4b6635508181` (fallback mirror: [manoboi888/Claw2](https://github.com/manoboi888/Claw2)) | No OSI-approved license / proprietary game assets | **Engine binary**: `web/Claw2.wasm` is fetched at build time and transpiled ahead-of-time via `wasm2c`. |
| [manoboi888/claw2-assets-packs](https://github.com/manoboi888/claw2-assets-packs) | `latest` release (`BaseAssets-v1.0.4.zip`, `Strings-v1.0.5.zip`, `*-v1.0.3.zip`) | Mirrors `captainclawnet/Claw2` release-index packs | **Build-time asset mirror**: pre-zipped asset packs fetched by `ps5/tools/fetch-assets.py` so builds do not hit GitHub API rate limits or break if upstream asset repos are removed. |

## Runtime, Vulkan Driver, and SDK

| Project | Pin / Source | License | How it is used |
| --- | --- | --- | --- |
| [lowbit/ps5-openrct2](https://github.com/lowbit/ps5-openrct2) | `e2d9a826846f8c706360df794d5ccc850a1c1ef0` | GPL-3.0 | **Copied verbatim**: `ps5/src/runtime/{libc.c,path.c,heap.c,dirent.c,log.c,thread.c,ps5runtime.h,ps5.ld}`, `ps5/src/runtime/stubs/libSceCommonDialog.txt`, and `ps5/tools/ps5-c++`. **Lightly edited copies**: `ps5/tools/{ps5-link,ps5-cc}` and SDL patches `0001`–`0003`. |
| [BlackBearRevived/ps5-native-app-boilerplate](https://github.com/BlackBearRevived/ps5-native-app-boilerplate) (formerly BlackBearReloaded) | `3aa44e2cdd71d84d5df475fd9c0271d7c8d4bd7e` | GPL-3.0-or-later | **Build-time native tooling** (fetched into `ps5/native/` by `fetch-deps.sh`): `app_crt.cpp`, `ps5-pie.ld`, `app-symbols.map`, `ps5-native-tool` FSELF/module builder, clean-room `libc.prx` generator, and `build-lapy-helper.py`. |
| [mihawk-99/PS5_Vulkan](https://github.com/mihawk-99/PS5_Vulkan) | Built via [`manoboi888/PS5_Vulkan-dist@20261227-7f492b4-1ba9874-b83202b`](https://github.com/manoboi888/PS5_Vulkan-dist/releases/tag/20261227-7f492b4-1ba9874-b83202b) | GPL-3.0-or-later | **Linked runtime & build reference**: RADV build/link recipe (`build-radv.sh`, `radv-link.sh`, `ps5-cross.ini`) and static localization of `radv-local.o` (following [mihawk-99/PS5_VulkanTemplate](https://github.com/mihawk-99/PS5_VulkanTemplate)). |
| [mihawk-99/PS5_Mesa](https://github.com/mihawk-99/PS5_Mesa) | Built via `manoboi888/PS5_Vulkan-dist` | MIT | **Linked GPU driver**: Mesa 26.2 RADV + ACO + NIR + PS5 winsys + `VK_KHR_display` VideoOut WSI (`wsi_common_videoout.c`), linked as `radv-local.o`. |
| [mihawk-99/PS5_PayloadSDK](https://github.com/mihawk-99/PS5_PayloadSDK) | Built via `manoboi888/PS5_Vulkan-dist` | GPL-3.0 | **Linked platform library**: `libps5platform.a` and `include/ps5platform` headers overlaid onto `ps5-payload-dev/sdk`. |
| [ps5-payload-dev/sdk](https://github.com/ps5-payload-dev/sdk) (John Törnblom) | `611893fc25ef3e138f5bc2c90d829d8b58174cd2` (`v0.42`) | GPL-3.0 | **Linked SDK & toolchain**: PS5 payload headers, `libSce*` stubs, libc++, and linker wrappers. |
| [ps5-payload-dev/SDL](https://github.com/ps5-payload-dev/SDL) | `ee4c47dc0d617b3bc8f35108f9956baf228a1322` | zlib | **Linked SDL2 library**: PS5 audio (`libSceAudioOut`), DualSense (`libScePad`), events, and software fallback video. |
| [rikleigh/parallax-browser](https://github.com/rikleigh/parallax-browser) | Reference | — | **Referenced**: static localization pattern (`radv-local.o`) and runtime shim symbols (`ps5/src/ps5_radv_shims.c`). |

## Port Architecture, Input, Storage, and Build Tools

| Project | Pin / Source | License | How it is used |
| --- | --- | --- | --- |
| [manoboi888/fallout2-ce-ps5](https://github.com/manoboi888/fallout2-ce-ps5) | Reference | GPL-3.0 | **Referenced & adapted**: repository layout, `Dockerfile`/`deps/pins.json` structure, SDL patches `0004`–`0005`, USB keyboard/mouse (`libSceKeyboard`/`libSceMouse` in `ps5/src/ps5_ext_input.c`), and `/data` elevation (`ps5/src/ps5_storage.c`). |
| [drakmor/ShadowMountPlus](https://github.com/drakmor/ShadowMountPlus) | Runtime contract (1.7beta4+) | MIT | **Referenced runtime contract**: `/data` sandbox elevation when available on the console. Not bundled. |
| [ArkSama/PS5-Lapy-JB-Daemon](https://github.com/ArkSama/PS5-Lapy-JB-Daemon) | Runtime contract (v1.2) | MIT | **Referenced runtime contract**: `/download0/elevate_proc` helper for `/data` access. Not bundled. |
| [madler/zlib](https://github.com/madler/zlib) | `v1.3.1` | zlib | **Build-time library**: compiled for host `ps5-native-tool` / `libc-builder`. |
| [WebAssembly/wabt](https://github.com/WebAssembly/wabt) | Ubuntu 24.04 `wabt` package | Apache-2.0 | **Build-time tool**: `wasm2c` transpiles `Claw2.wasm` into C sources (`ps5/build/gen/Claw2*.c`). |
