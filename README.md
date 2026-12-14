# Claw 2 for PlayStation 5 (`PPSA99743`)

A standalone, browserless native PlayStation 5 homebrew port of [Claw 2](https://github.com/captainclawnet/Claw2) (`PPSA99743`).

Instead of running a browser or WebAssembly JIT, this port transpiles `Claw2.wasm` ahead-of-time to native `x86_64-sie-ps5` C (`-O3 -march=znver2`) via `wasm2c`, links Mesa's **RADV Vulkan** driver (`PS5_Mesa`) for GPU-accelerated 16:9 / 4:3 VideoOut scaling, and bridges SDL3/Emscripten/WASI to PS5 `libSceAudioOut`, `libScePad` (DualSense + rumble), `libSceKeyboard`, and `libSceMouse`.

> **No prebuilt binary is distributed.** Because `Claw2` assets and `Claw2.wasm` are combined with GPL-3.0 PS5 runtime code, any compiled package is for **personal, non-commercial use only and must not be redistributed**. See [NOTICE.md](NOTICE.md) and [CREDITS.md](CREDITS.md).

---

## Features

- **RADV Vulkan Hardware Presentation**: Blits and scales frames on the PS5 Navi21 GPU (`VK_KHR_display` / VideoOut, `VK_PRESENT_MODE_FIFO_KHR`) using prebuilt RADV binaries from [`manoboi888/PS5_Vulkan-dist`](https://github.com/manoboi888/PS5_Vulkan-dist), with automatic `SDL_RENDERER_SOFTWARE` fallback.
- **Configurable 16:9 & 4:3 Scaling**: Defaults to `16:9` full-screen; press **L1 + R1** anytime to toggle `16:9` ↔ `4:3` and persist the setting. *(Note: `Claw2.wasm` renders internally to a fixed `640x480` framebuffer, so `16:9` scales the output image to fill the widescreen display.)*
- **DualSense + USB Keyboard & Mouse**: Full DualSense support with rumble, single-step menu navigation, **Circle** (`○`) Back in menus, DualSense labels in the in-game Help screen, working in-game **Quit** confirmation, plus external USB keyboard (`libSceKeyboard`) and mouse (`libSceMouse`).
- **Persistent `/data/claw2` Storage**: Uses `ShadowMountPlus` (1.7beta4+) or `Lapy JB Daemon` (`/download0/elevate_proc`) to store all config and saves in `/data/claw2/`, falling back cleanly to `/download0/claw2/`.

---

## Controls

| DualSense Input | Gameplay | Menu / UI |
| :--- | :--- | :--- |
| **D-Pad / Left Stick** | Move / Climb / Crouch | Navigate |
| **Right Stick** | — | Move Menu Cursor |
| **R2 / R3** | — | Click / Select Menu Item |
| **Cross (`✕`)** | Jump | Confirm / Select |
| **Square (`□`)** | Melee Attack (Sword) | — |
| **Circle (`○`)** | Special Attack (Pistol / Magic / Dynamite) | Back / Cancel |
| **Triangle (`△`) / R1** | Lift / Throw / Cycle Weapon | — |
| **Options** | Pause / In-Game Menu | Close Menu |
| **Touchpad** | Confirm / Quick Action | Confirm |
| **L1 + R1** | Toggle `16:9` ↔ `4:3` | Toggle `16:9` ↔ `4:3` |

USB **Keyboards** (arrows, Space, Enter, Escape, Ctrl, Alt, Shift, A–Z, 0–9) and **Mice** work alongside the DualSense.

---

## Configuration & Saves (`/data/claw2`)

- **Save files**: `settings.ini`, `CLAW.USR`, `Players/`
- **Config (`/data/claw2/claw2-ps5.ini`)**:
  ```ini
  [Video]
  AspectRatio=16:9   # 16:9 or 4:3
  Filter=linear      # linear or nearest
  Renderer=vulkan    # vulkan or software

  [Input]
  CursorSpeed=340    # Right Stick menu cursor speed in px/sec (100-800)

  [Debug]
  PerfLog=off        # off or on (log slow frames >= 17ms to claw2-ps5.log)
  ```

---

## Building from Source (Docker)

All upstream dependencies and commits are pinned in [`deps/pins.json`](deps/pins.json).

```bash
# Build the full PS5 package (dist/PPSA99743.zip) inside the pinned Ubuntu 24.04 container
bash tools/build-local.sh
```

Or build in a **private GitHub fork** by running *Actions → Build title ZIP → Run workflow*.

### Installing on PS5
1. Extract `dist/PPSA99743.zip` and upload `PPSA99743/` to `/data/homebrew/PPSA99743/` via FTP.
2. Register `PPSA99743` with your homebrew loader (**etaHEN** or **ShadowMountPlus**) and launch **Claw 2**.

---

## Documentation
- [`docs/01-parallax-browser-wasm-ps5.md`](docs/01-parallax-browser-wasm-ps5.md)
- [`docs/02-fallout2-ce-ps5-porting.md`](docs/02-fallout2-ce-ps5-porting.md)
- [`docs/03-wasm-without-browser-ps5.md`](docs/03-wasm-without-browser-ps5.md)
- [`docs/04-claw2-architecture-assets-controls.md`](docs/04-claw2-architecture-assets-controls.md)
- [`docs/05-radv-vulkan-ps5.md`](docs/05-radv-vulkan-ps5.md)
- [`docs/06-updating-upstream-wasm.md`](docs/06-updating-upstream-wasm.md)
