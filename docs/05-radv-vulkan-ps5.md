# RADV Vulkan Hardware Rendering on PS5 (`PPSA99743`)

Research reference: [`rikleigh/parallax-browser`](https://github.com/rikleigh/parallax-browser) (`radv-object.sh`, `spikes/15-radv-only/`), [`mihawk-99/PS5_Vulkan`](https://github.com/mihawk-99/PS5_Vulkan), and [`mihawk-99/PS5_VulkanTemplate`](https://github.com/mihawk-99/PS5_VulkanTemplate).

## Why Software Rendering Stuttered
Originally, `claw2-ps5` used `SDL_CreateRenderer(..., SDL_RENDERER_SOFTWARE)` with `SDL_HINT_FRAMEBUFFER_ACCELERATION=0`. Even though `Claw2.wasm` renders its internal 2D buffer on CPU, scaling and blitting `640×480` → `1920×1080` BGRA on CPU every frame (plus `SDL_Delay` frame-pacing jitter) competed with heavy level regions and palette/shader passes, causing periodic slow-motion drops.

## How RADV Works on PS5
1. **Mesa RADV PS5 Winsys ([`mihawk-99/PS5_Mesa`](https://github.com/mihawk-99/PS5_Mesa), distributed via [`manoboi888/PS5_Vulkan-dist`](https://github.com/manoboi888/PS5_Vulkan-dist))**:
   - Compiles Mesa's open-source AMD Vulkan driver (`libvulkan_radeon.a`, Navi21 / RDNA2) with `-Dradv-winsys=ps5` (`VK_KHR_display` directly over PS5 VideoOut/AGC, no X11/Wayland).
   - Host build tools (`mesa_clc`, `vtn_bindgen2`) are built first for OpenCL/SPIR-V internal kernels; then RADV is cross-compiled with `prospero-clang` (`llvm=disabled`, `amd-use-llvm=false`, `shader-cache=enabled`).
2. **Symbol Localization (`radv-local.o`)**:
   - `ld.lld -r --whole-archive libvulkan_radeon.a -o radv-whole.o`
   - Undefined weak (`w`) Mesa dispatch entrypoints are nulled as `.set sym, 0` because PS5's `ps5-native-tool` rejects any undefined symbols.
   - `llvm-objcopy --strip-debug --keep-global-symbols` hides all internal Mesa symbols except the three Vulkan ICD entrypoints:
     - `vk_icdGetInstanceProcAddr`
     - `vk_icdNegotiateLoaderICDInterfaceVersion`
     - `vk_icdGetPhysicalDeviceProcAddr`
3. **Title Runtime Shims (`ps5/src/ps5_radv_shims.c`)**:
   - `__cpu_model` with Zen 2 AVX2 bit (`1u << 10`) for `addrlib`'s swizzler.
   - `open_memstream`, `posix_fallocate`, `fstatat`, `readlink`, and `dlopen`/`dlsym`/`dlclose`/`dladdr` stubs so `libc.a`'s `syscalls.o` and `dlfcn.o` are never pulled in.
   - 2 MiB thread stacks via `ps5-link`'s `--wrap=pthread_create` (RADV's NIR/ACO passes exceed PS5's 64 KiB default stack).

## Claw 2's RADV Presenter (`ps5/src/ps5_vulkan.c`)
- Initializes RADV directly via `vk_icdGetInstanceProcAddr` (`#define VK_NO_PROTOTYPES`), skipping `SDL_INIT_VIDEO` so RADV owns `sceVideoOut` exclusively.
- Creates a `1920×1080` `VK_FORMAT_B8G8R8A8_UNORM` swapchain (`VK_PRESENT_MODE_FIFO_KHR` vsync).
- Uploads Claw 2's RGBA framebuffer into a persistently mapped host-visible `VkBuffer` → `VK_FORMAT_R8G8B8A8_UNORM` `VkImage`, then executes a GPU `vkCmdBlitImage` (linear or nearest filter) to either full `1920×1080` (`16:9`) or centered `1440×1080` (`4:3`) with black clear.
- Falls back cleanly to `SDL_RENDERER_SOFTWARE` if `Renderer=software` is set in `/data/claw2/claw2-ps5.ini` or if Vulkan init fails.
