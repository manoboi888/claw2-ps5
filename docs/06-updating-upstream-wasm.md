# Updating `Claw2.wasm` from Upstream

When [`captainclawnet/Claw2`](https://github.com/captainclawnet/Claw2) publishes a new `web/Claw2.wasm` and `web/Claw2.js`, most of the PS5 port (Vulkan presentation, DualSense/USB input, audio, storage, ThinLTO, fixed linear memory, `__builtin_setjmp` EH, and all `Claw2-impl.h` optimizations) works unchanged.

The main thing that shifts on every Emscripten rebuild is the **`ASM_CONSTS` byte-offset table** used by `ps5/src/asm_consts.c` and `ps5/src/audio_shim.c`.

---

## 1. Automated Update (`tools/update-wasm.py`)

Run from the repository root:

```bash
# Preview what would change against latest upstream HEAD (no files modified)
python3 tools/update-wasm.py --latest --sync-assets --dry-run

# Apply the update (remaps ASM_CONSTS IDs and updates deps/pins.json)
python3 tools/update-wasm.py --latest --sync-assets

# Or target a specific upstream commit SHA:
python3 tools/update-wasm.py --commit <40-char-sha> --sync-assets
```

### What `tools/update-wasm.py` automates
1. Fetches `web/Claw2.js` for the old pinned commit and the new target commit.
2. Parses `var ASM_CONSTS = { ... };` from both JS files.
3. Remaps every `case <id>:` in `ps5/src/asm_consts.c` and `ps5/src/audio_shim.c` by matching the normalized JS function body (with fuzzy fallback for minor edits).
4. Prints any **fuzzy**, **unmapped**, or **brand-new** upstream `ASM_CONSTS` entries so you can inspect them.
5. Updates `Claw2.pin` (and, with `--sync-assets`, `assets_packs.packs`) in `deps/pins.json`.

---

## 2. Transpile & Verify Generated C Invariants

After updating `deps/pins.json` and `ASM_CONSTS`:

```bash
# Transpile new Claw2.wasm, run optimize-wasm2c.py, and compile host smoke binary
bash tools/test-core.sh

# Verify CClawMgr state-tracking offsets (+156u / +24u) and state ID table (3/4)
python3 tools/update-wasm.py --old-js .cache/Claw2/web/Claw2.js --new-js .cache/Claw2/web/Claw2.js --dry-run --check-gen
```

### What to check if `test-core.sh` or `--check-gen` reports issues

| Symptom | Where to check | What to do |
|---|---|---|
| `[UNMAPPED]` or `[FUZZY]` `ASM_CONSTS` | `ps5/src/asm_consts.c`, `ps5/src/audio_shim.c` | Compare old vs. new `Claw2.js` `ASM_CONSTS` entry and update the `case` / handler manually. |
| `[NEW]` `ASM_CONSTS` entry | `ps5/src/asm_consts.c` | Check if upstream added new audio/video/gamepad/UI JS hooks that should not be a no-op `return 0;`. |
| Undefined `w2c_env_invoke_*` at link | `ps5/src/emscripten_eh.c` | Add the missing `INVOKE_RET(...)` or `INVOKE_VOID(...)` macro line at the bottom of `emscripten_eh.c`. |
| Undefined `w2c_env_*` import at link | `ps5/src/emscripten_core.c` / `wasi_posix.c` / `emscripten_gl_stubs.c` | Add the missing Emscripten/WASI import implementation or stub. |
| `--check-gen` warns on `+156u` / `+24u` or state IDs | `ps5/src/wasi_posix.c` (`claw_on_state_refresh`) | Inspect `CClawMgr::refreshSocialPresence()` in `ps5/build/gen/Claw2_*.c` and update the `activeState` or `getStateId()` vtable offset / state IDs. |
| `Claw2-impl.h` `optimize-wasm2c.py` error | `ps5/tools/optimize-wasm2c.py` | Usually only needed if the Docker image's `wabt` (`wasm2c`) version was upgraded. |

> Note: `ps5/tools/optimize-wasm2c.py` searches all `Claw2_*.c` shards for `CClawMgr::refreshSocialPresence`, so functions moving between shards (`Claw2_0.c`..`Claw2_7.c`) are handled automatically.

---

## 3. Sync Asset Packs (if upstream assets changed)

If `--sync-assets` updated any tags in `deps/pins.json`:
1. Ensure [`manoboi888/claw2-assets-packs`](https://github.com/manoboi888/claw2-assets-packs) `latest` release already contains the new `<PackName>-<tag>.zip` (its `sync-assets.yml` workflow syncs periodically, or can be triggered manually via `workflow_dispatch`).
2. Re-run `python3 ps5/tools/fetch-assets.py` (done automatically inside `tools/build-local.sh`).

---

## 4. Full PS5 Build & Console Verification

```bash
# Build dist/PPSA99743.zip inside the pinned Docker container
bash tools/build-local.sh
```

Deploy `dist/PPSA99743/eboot.bin` (and `dist/PPSA99743/assets/` if asset packs changed) to `/data/homebrew/PPSA99743/` on PS5 via FTP and verify:
- Boot to main menu, Right Stick cursor, audio, and gameplay.
- Circle (`○`) Back in menus and Special Attack in gameplay (including after opening & closing the pause menu with **Options**).
- `16:9` ↔ `4:3` toggle (**L1 + R1**) and **Quit** confirmation.

Once verified on PS5, commit `deps/pins.json`, `ps5/src/asm_consts.c`, `ps5/src/audio_shim.c`, and any needed C updates.
