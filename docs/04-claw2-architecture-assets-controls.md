# Claw2 Architecture, Asset System, and Control Scheme

Analyzed from local repository files: `web/Claw2.html`, `web/Claw2.js`, `web/Claw2.wasm`, `scripts/CacheWebAssets.py`, `.github/workflows/pages.yml`, and `README.md`.

---

## 1. How Claw2 Runs

Claw2 is a C++ reimplementation of Monolith Productions' 1997 *Captain Claw*, cross-compiled with **Emscripten** using **SDL3** (`SDL3` JS glue + `emscripten_gl*` OpenGL ES 2.0 / WebGL 1 + WebAudio) and a custom browser shell (`web/Claw2.html`, `web/Claw2.js`).

### Startup & Main Loop Lifecycle
1. `web/Claw2.html` loads `claw-config.js` (which sets `globalThis.CLAW_ASSET_BASE_URL`), renders the animated loading sprite (`clawBootstrapClaw`), and loads `Claw2.js` (`noInitialRun: true`).
2. `Module.preRun` mounts **IDBFS** at `/save`, syncs persisted saves, and downloads `BaseAssets` (level `0` = shared UI, palettes, worlds, shaders, loading screens) + language assets (`settings.ini` `Language` / `AudioLanguage`, defaulting/falling back as configured).
3. Once `Claw2.wasm` initializes (`onRuntimeInitialized`), the user clicks or presses `Enter`/`Space`, calling `Module.callMain(args)` (`__main_argc_argv` in `Claw2.wasm`).
4. The game registers its frame callback with `emscripten_set_main_loop` and signals `Module.clawStarted()` (`ASM_CONST` `925821`).

### WASM Binary Summary (`web/Claw2.wasm`, 6.7 MiB)
- **347 Imports** across 2 modules:
  - `wasi_snapshot_preview1` (9 imports): `environ_sizes_get`, `environ_get`, `clock_time_get`, `fd_close`, `fd_write`, `fd_read`, `fd_fdstat_get`, `fd_seek`, `random_get`.
  - `env` (338 imports):
    - **C++ Exceptions & Indirect Calls**: `invoke_*` (~50 signatures), `__cxa_throw`, `__cxa_begin_catch`, `__cxa_end_catch`, `__cxa_rethrow`, `__cxa_find_matching_catch_*`, `__resumeException`, `llvm_eh_typeid_for`, `__cxa_uncaught_exceptions`, `__cxa_current_primary_exception`, `__cxa_rethrow_primary_exception`.
    - **Emscripten Core / Time / Memory**: `emscripten_set_main_loop`, `emscripten_cancel_main_loop`, `emscripten_set_main_loop_timing`, `emscripten_get_main_loop_timing`, `emscripten_get_now`, `emscripten_date_now`, `emscripten_get_heap_max`, `emscripten_resize_heap`, `emscripten_has_asyncify`, `emscripten_sleep`, `_abort_js`, `__assert_fail`, `_tzset_js`, `_localtime_js`, `_gmtime_js`.
    - **POSIX Syscalls (`__syscall_*`)**: `openat`, `fcntl64`, `ioctl`, `getcwd`, `mkdirat`, `getdents64`, `unlinkat`, `rmdir`, `renameat`, `fstat64`, `stat64`, `newfstatat`, `lstat64`, `fdatasync`, `fchmod`, `chmod`, `ftruncate64`.
    - **WebGL / OpenGL ES 2.0 (`emscripten_gl*` + `emscripten_webgl_*`)**: ~140 standard GLES2/WebGL calls (`glCreateShader`, `glTexImage2D`, `glDrawArrays`, `glDrawElements`, `glUseProgram`, `glViewport`, `glScissor`, `glBlendFunc`, etc.) plus `emscripten_webgl_create_context` / `make_context_current` / `destroy_context`.
    - **Input & Windowing**: `emscripten_sample_gamepad_data`, `emscripten_get_num_gamepads`, `emscripten_get_gamepad_status`, `emscripten_set_gamepadconnected_callback_on_thread`, `emscripten_set_gamepaddisconnected_callback_on_thread`, `emscripten_set_keydown/keyup/keypress_callback_on_thread`, `emscripten_set_wheel/resize/focus/blur/visibilitychange_callback_on_thread`, `emscripten_get_screen_size`, `emscripten_get_element_css_size`, `emscripten_set_canvas_element_size`, etc.
    - **WebSockets & Discord Activity**: `emscripten_websocket_*` (9 imports), `clawActivity*` / `clawLobby*` (8 imports).
    - **Inline JS (`EM_ASM`)**: `emscripten_asm_const_int`, `emscripten_asm_const_ptr`, `emscripten_asm_const_double` (+ `*_sync_on_main_thread`), `emscripten_run_script`.
- **165 `ASM_CONSTS` entries** in `Claw2.js`:
  - **SDL3 WebAudio** (`AudioContext`, `createScriptProcessor`, `dynCall("ip", cb, [userdata])`).
  - **SDL3 Mouse/Pointer/Window/Dialog/Clipboard** helpers.
  - **Gamepad Rumble**: `navigator.getGamepads()[i].vibrationActuator.playEffect("dual-rumble", ...)`.
  - **Claw2 Custom Shaders** (CPU-to-WebGL-to-CPU offscreen pixel processors):
    - `clawRenderPalette`: Applies 256-color palette lookup + optional character color overrides (`hatColor`, `coatColor`, `trousersColor`, `bootsColor`) to an RGBA buffer.
    - `clawRenderText`: Renders shaded/outlined bitmap text using `/BaseAssets/SHADERS/SHADEDTEXT.FRAG`.
  - **On-demand Asset & Language Hooks**: `clawRequestLevel(level, audioLanguage)`, `clawRequestLanguage(pack)`, `clawLanguages[pack].status`, `clawLevels[level].status`.
  - **Analytics / Discord / Touch**: `clawAnalytics.*`, `clawDiscordActivity.*`, `clawTouchActions`, `clawTakeTouchKey`.

---

## 2. How Claw2 Downloads and Stores Assets

### Single-Source GitHub Releases (`scripts/CacheWebAssets.py`)
Assets are never checked into `Claw2` git. Instead, `CacheWebAssets.py` fetches verified releases from 9 GitHub repositories under `captainclawnet`:
- `BaseAssets` → installs to `/BaseAssets/`
- `Strings` → installs to `/LangAssets/<LANG>/STRINGS.INI`
- Language packs (`BR`, `DE`, `EN`, `ES`, `JP`, `PL`, `RU`) → install to `/LangAssets/<LANG>/`

Each release has a `manifest.json` (schema v1) listing every file's relative `path`, `size`, `sha256`, and release asset filename (`f-<sha256(path)>` or `<LANG>.INI` for `Strings`).

### Runtime VFS Layout & On-Demand Loading (`web/Claw2.js`)
At runtime, the game expects an Emscripten virtual filesystem rooted at `/` with:
- `/BaseAssets/`
  - `ASSETS/`, `LOADINGS/LEVEL*.PNG`, `MUSICS/`, `PALETTES/`, `SHADERS/SHADEDTEXT.FRAG`, `TILES/LEVEL1..14/`, `WORLDS/`, `LEVEL1..14/`
- `/LangAssets/`
  - `<LANG>/STRINGS.INI` and `<LANG>/...` audio/assets (`EN`, `PL`, `DE`, `ES`, `BR`, `JP`, `RU`)
- `/save/`
  - `settings.ini` (INI config, e.g., `[General]` `Language=`, `AudioLanguage=`)
  - `CLAW.USR` (user profile, progress, keyboard & gamepad bindings)

In the browser, `BaseAssets` level `0` (shared assets + loading screens) is downloaded during `preRun`, while `LEVEL1`..`LEVEL14` and language packs are downloaded on demand via `clawRequestLevel()` / `clawRequestLanguage()` and cached in browser Cache Storage.

**For the native PS5 port**: We can pre-download and SHA-256-verify all 9 packs (`BaseAssets`, `Strings`, `EN`, etc.) at build/package time using `CacheWebAssets.py`'s manifest protocol, place them in the title's asset directory (`/app0/assets/BaseAssets` and `/app0/assets/LangAssets`), and make `clawRequestLevel()` / `clawRequestLanguage()` immediately report status `1` (ready), while routing `/save/` to `/data/claw2/save/` (or `/download0/claw2/save/`).

---

## 3. Control Scheme & DualSense Mapping

### Existing Controls in `Claw2`
`Claw2.wasm` already supports three input modalities:
1. **Keyboard** (SDL3 `SDL_KEYDOWN`/`SDL_KEYUP`):
   - Movement: Arrow keys (`Up`, `Down`, `Left`, `Right` — climb, crouch/look down, move left/right)
   - Actions: Attack (Sword), Jump, Special / Fire Weapon (Pistol / Magic Claw / Dynamite), Switch Special Weapon, Lift/Throw, Menu (`Escape` / `Enter`).
2. **Touch Controls** (`touch-controls.js` bitmask in `Module.clawTouchActions`):
   - `1` = Jump
   - `2` = Attack
   - `4` = Special attack (fire weapon)
   - `8` = Switch special weapon
   - `16` = Select menu item
   - `32` = Back or cancel
   - `64` = Open in-game menu
   - `16777216` (`1<<24`) = Left, `33554432` (`1<<25`) = Right, `67108864` (`1<<26`) = Up, `134217728` (`1<<27`) = Down
3. **Gamepad** (`Claw2.wasm` has native `SDL_Gamepad` + Emscripten Gamepad API + `DualSense Wireless Controller` support, with bindings stored in `/save/CLAW.USR`, plus `vibrationActuator` rumble!).

### Sensible DualSense Controller Scheme for PS5
Because `Claw2.wasm` natively handles `SDL_Gamepad` (via `emscripten_get_gamepad_status` / `GamepadFaceDown`, `GamepadDpad*`, `GamepadLStick*`, etc.) AND we can also synthesize SDL keyboard/mouse events for menus or unmapped shortcuts, the DualSense mapping should provide both native Gamepad API input and ergonomic defaults:

| DualSense Input | Gameplay Action | Menu / UI Action |
| :--- | :--- | :--- |
| **D-Pad / Left Stick** | Move Left/Right, Climb Up/Down, Crouch (Down) | Navigate menu items |
| **Cross (`✕`)** (`FaceDown`) | Jump | Confirm / Select (`Enter`) |
| **Square (`□`)** (`FaceLeft`) | Melee Attack (Sword) | — |
| **Circle (`○`)** (`FaceRight`) | Special Attack (Fire Pistol / Magic / Dynamite) | Back / Cancel (`Escape`) |
| **Triangle (`△`)** (`FaceUp`) | Lift / Throw (or secondary action) | — |
| **R1 / L1** | Cycle Special Weapon (Pistol / Magic / Dynamite) | — |
| **R2 / L2** | Alternate Special / Crouch-Jump or Quick Magic/Dynamite | — |
| **Options** | Pause / In-Game Menu (`Escape`) | Close Menu |
| **Touchpad Click** | Map / HUD / Quick Save or Menu shortcut | Confirm |
| **Right Stick** | Look / Camera peek (Up/Down/Left/Right) | — |
| **Rumble** | Forward `vibrationActuator` (`ASM_CONST` `945700`) to `SDL_GamepadRumble` (`libScePad`) | — |
