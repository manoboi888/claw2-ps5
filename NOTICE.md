# Third-Party Notices & Licensing

## Project License
The original PS5 host shim, build scripts, and integration code in this repository are licensed under the **GNU General Public License v3.0** (`LICENSE`).

## Upstream Component Licenses

| Component | Source | License |
| :--- | :--- | :--- |
| `Claw2` (`Claw2.wasm` & game assets) | `captainclawnet/Claw2` | No OSI-approved license / proprietary game assets |
| `ps5-payload-sdk` | `ps5-payload-dev/sdk` | GPL-3.0 |
| `ps5-native-app-boilerplate` | `manoboi888/ps5-native-app-boilerplate` | GPL-3.0-or-later |
| `PS5_Mesa` (RADV + VideoOut WSI) | `mpereiraesaa/PS5_Mesa` | MIT |
| `SDL2` (PS5 port) | `ps5-payload-dev/SDL` | zlib |
| `zlib` | `madler/zlib` | zlib |
| `wabt` (`wasm2c`) | `WebAssembly/wabt` | Apache-2.0 |

## Binary Redistribution Policy
Because the compiled PS5 package (`PPSA99743.zip`) links **GPL-3.0** runtime/SDK code with `captainclawnet/Claw2` (which has no OSI-approved open-source license and fetches original *Captain Claw* assets), **no prebuilt binary or asset bundle is distributed by this repository**.

- Public repositories and public forks must remain **source-only** (`port-checks.yml` verifies no binaries/assets are committed, and `build-title.yml` skips artifact upload on public repositories).
- Users may build `PPSA99743.zip` locally (`bash tools/build-local.sh`) or in a **private fork** via GitHub Actions for **personal, non-commercial use only** — **do not redistribute** the resulting ZIP or `eboot.bin`.
