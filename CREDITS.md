# Credits

`claw2-ps5` builds upon the work of many open-source projects and contributors:

- **[captainclawnet/Claw2](https://github.com/captainclawnet/Claw2)** (Zax37 & contributors) — WebAssembly C++ reimplementation of *Captain Claw* (1997, Monolith Productions).
- **[manoboi888/fallout2-ce-ps5](https://github.com/manoboi888/fallout2-ce-ps5)** — PS5 native folder app build architecture, `ps5-native-app-boilerplate` integration, `/data` elevation (`ShadowMountPlus` + `Lapy JB Daemon`), USB keyboard/mouse (`libSceKeyboard`/`libSceMouse`) ABI & translation, and reproducible packaging layout.
- **[rikleigh/parallax-browser](https://github.com/rikleigh/parallax-browser)** & **[manoboi888/mirror-rikleigh-parallax-browser](https://github.com/manoboi888/mirror-rikleigh-parallax-browser)** — RADV Vulkan integration and static localization (`radv-local.o`) on PS5.
- **[mpereiraesaa/PS5_Mesa](https://github.com/mpereiraesaa/PS5_Mesa)** (MIT) — Mesa 26.2 RADV driver with PS5 `VK_KHR_display` VideoOut WSI (`wsi_common_videoout.c`) and PS5 winsys.
- **[ps5-payload-dev/sdk](https://github.com/ps5-payload-dev/sdk)** (GPL-3.0) — PS5 payload SDK, headers, `libSce*` stubs, and `libps5platform`.
- **[ps5-payload-dev/SDL](https://github.com/ps5-payload-dev/SDL)** (zlib) — SDL2 PS5 video, audio (`libSceAudioOut`), and DualSense (`libScePad`) backend.
- **[manoboi888/ps5-native-app-boilerplate](https://github.com/manoboi888/ps5-native-app-boilerplate)** (GPL-3.0-or-later) — Native PS5 folder app CRT, linker script, `ps5-native-tool` FSELF signer, and clean-room `libc.prx` builder.
- **[WebAssembly/wabt](https://github.com/WebAssembly/wabt)** (Apache-2.0) — `wasm2c` ahead-of-time WebAssembly-to-C transpiler.
- **[madler/zlib](https://github.com/madler/zlib)** (zlib) — Compression library used by native build tools and RADV.
- **[ShadowMountPlus](https://github.com/drakmor/ShadowMountPlus)** & **[PS5-Lapy-JB-Daemon](https://github.com/ArkSama/PS5-Lapy-JB-Daemon)** (MIT) — PS5 `/data` sandbox elevation support.
