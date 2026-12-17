# PicoScreen

[![C11](https://img.shields.io/badge/C-11-00599C?style=for-the-badge&logo=c&logoColor=white)](https://en.cppreference.com/w/c)
[![LVGL 9.6](https://img.shields.io/badge/LVGL-9.6-00A0B0?style=for-the-badge)](https://lvgl.io/)
[![Static musl](https://img.shields.io/badge/static-musl-2E7D32?style=for-the-badge)](docs/BENCHMARKS.md)
[![RAM](https://img.shields.io/badge/RAM-~1.0--2.2%20MiB-1565C0?style=for-the-badge)](docs/BENCHMARKS.md)
[![Idle CPU](https://img.shields.io/badge/idle%20CPU-%3C1.5%25-2E7D32?style=for-the-badge)](docs/BENCHMARKS.md)
[![Dependencies](https://img.shields.io/badge/dependencies-0-6A1B9A?style=for-the-badge)](#what-is-picoscreen)
[![License](https://img.shields.io/badge/license-Source--Available%20(All%20Rights%20Reserved)-B71C1C?style=for-the-badge)](LICENSE)

**A tiny, static, Material 3 Expressive touchscreen UI for Klipper, Kalico, and Moonraker printers.**

## What is PicoScreen?

PicoScreen is a native kiosk-style control panel for 3D printer host displays.
It is written in pure C11 on LVGL 9.6 with a standalone Material 3 Expressive
component library (`libs/m3e`), speaks directly to Moonraker over raw
non-blocking POSIX HTTP/WebSocket in one `poll()` loop, and ships as a stripped
static `musl` ELF with zero runtime library dependencies.

- **Material 3 Expressive UI.** HCT dynamic-seed palettes, light/dark themes,
  expressive spring motion, consistent 48 px touch targets, and a responsive
  layout for small kiosk panels.
- **Transparent 3D slicer previews.** True transparent RGB565A8 thumbnails and
  maximized Home library previews, plus bed mesh, temperature graphs, console,
  tune/calibration, Spools/Spoolman, and capability-gated camera, dryer, USB,
  chamber, and MMU/AFC surfaces.
- **Adaptive 60 to 2 to 0 FPS engine.** Up to 60 FPS during touch/animation,
  about 2 FPS when idle awake with changed-only updates, and 0 FPS with paused
  timers when the display is blanked.
- **Kalico / Klipper / Moonraker native.** Runtime discovery of hardware and
  firmware capabilities, streaming bounded JSON parsing, reconnect with capped
  backoff, and no browser, cloud service, Python, Node, or shared libraries on
  the device.

### Verified Hardware and Metrics

Latest recorded on-device qualification is from the v0.0.1 release
(`docs/STATUS.md`, `docs/BENCHMARKS.md`). For newer release status (including
any v0.0.2 build), check the repository's GitHub Releases page and
`docs/STATUS.md`; unverified numbers are not claimed here.

| Device | Architecture | Display | Tier | Idle CPU | VmRSS | Threads |
| --- | --- | --- | --- | ---: | ---: | ---: |
| Elegoo Centauri Carbon 2 | `armv7l` (`arm-linux-musleabihf`) | 532x300 32bpp | `balanced` | 0.800% (8 ticks / 10.0 s) | 1024-1176 kB soak (868-924 settled) | 1 |
| Creality K1 Max | `mips` (`mipsel-linux-musleabi`) | 480x800 raw, 800x480 logical (`display_rotate: 90`) | `balanced` | 1.199% (12 ticks / 10.0 s) | 2188 kB (~2.1 MiB) | 1 |
| Host benchmark (WSL2 x86_64 static musl) | `x86_64-linux-musl` | 800x480 mock | `ultra-eco` to `full` | 0.0-0.1% | 2060-2248 KiB | 1 |

On the Centauri Carbon 2, the v0.0.1 `armv7/balanced` binary is 1,261,788 bytes
stripped (SHA-256 `e4c00ba9…5256ccd`) and measured 1024-1176 kB VmRSS in a 60 s
soak (868-924 kB settled, ~1.0 MiB) versus a 6800 kB GrumpyScreen baseline
re-measured on the same panel. On the K1 Max, the v0.0.1 `mipsel/balanced`
binary is 1,696,996 bytes stripped (SHA-256 `daa8f535…200c6790`) and measured
2188 kB VmRSS (~2.1 MiB) with thumbnails enabled; `/dev/fb0` mapping reports
0 kB Rss/Pss in smaps on that kernel, and the ARGB32 framebuffer alpha is
forced opaque.
Physical-screen `dp` scaling renders the 532x300 3.5" panel at 100% and the
800x480 4.3" logical panel at ~125%. Full measurements, cross-build sizes, and
reproducibility hashes are in [`docs/BENCHMARKS.md`](docs/BENCHMARKS.md).

## Choose Your Path

PicoScreen uses a three-tier distribution model:

1. **Self-Installers & Non-Commercial Custom ROMs:** Free to use and bundle
   **official unmodified** release binaries with attribution (`MrScarl3t`),
   included `LICENSE`/`THIRD_PARTY_LICENSES.md`, and intact `SHA256SUMS`.
2. **Contributors:** Forks and Pull Requests are welcome under the
   [CONTRIBUTING.md](CONTRIBUTING.md) CLA, which grants `MrScarl3t` full
   commercial relicensing ownership of accepted contributions.
3. **OEMs & Commercial Hardware Vendors:** A **paid written commercial
   license** from `MrScarl3t` is required via
   [github.com/MrScarl3t/picoscreen](https://github.com/MrScarl3t/picoscreen)
   before pre-installing or commercially distributing PicoScreen.

### OEMs and Commercial Hardware Vendors

PicoScreen ships as a single static executable with no OS dependencies and a
sub-2 MiB binary footprint, making it suitable for appliance firmware and
locked-down kiosk images. **OEMs, hardware manufacturers, and commercial
distributors must obtain a paid written commercial license from MrScarl3t via
[github.com/MrScarl3t/picoscreen](https://github.com/MrScarl3t/picoscreen)
before pre-installing or commercially distributing PicoScreen** (see
[LICENSE](LICENSE)).

Locked-down deployment controls include:

- Runtime `policy.cfg` for feature locks (`allow_dev_mode`, `allow_config_ui`,
  `allow_theme_edit`, `allow_network_edit`, `allow_printers_edit`,
  `allow_updates_ui`, `allow_wizard`, `allow_terminal`, `allow_calibration`,
  `lock_settings`).
- Installer flags `--oem-disable-dev`, `--oem-hide-cfg` (hidden config at
  `$PREFIX/var/.picoscreen.cfg`, mode `0600`), and `--oem-policy <file>`.
- Compile-time `-DPS_OEM_LOCK_DEV=ON` to compile developer mode out of the
  binary.
- Factory Reset preserves OEM policy because `policy.cfg` is separate from user
  preferences.

Start with the [OEM and Custom ROM Integration Guide](docs/OEM_GUIDE.md).

### Self-Installers

Install only Official Release archives from this repository's GitHub Releases
page. End users may use official unmodified release binaries free of charge
under the license terms. Local source builds are for development and Pull
Requests, not for redistribution.

1. **Download and verify** the archive matching your printer's architecture and
   tier, plus `SHA256SUMS`:
   ```sh
   sha256sum -c SHA256SUMS
   ```
2. **Extract and install** with the verified bundle installer:
   ```sh
   tar -xzf picoscreen-<version>-<isa>-<tier>.tar.gz
   cd picoscreen-<version>-<isa>-<tier>
   sh install.sh --prefix /user-resource/picoscreen --yes
   # later:  sh install.sh --prefix /user-resource/picoscreen --upgrade --yes
   # revert: sh install.sh --prefix /user-resource/picoscreen --rollback --yes
   ```
   `install.sh` verifies the bundle hashes from `BUILD-INFO`, never starts the
   binary, and writes only below `--prefix`.
3. **Start and switch safely.** On OpenCentauri Cosmos, install
   `picoscreen.initd` as `/etc/init.d/picoscreen` and use the safe switcher:
   ```sh
   picoscreen-switch.sh enable    # remember prior UI, select picoscreen, start
   picoscreen-switch.sh disable   # restore prior UI and stop picoscreen
   picoscreen-switch.sh status
   ```
   On first boot, the 5-step wizard covers language, display orientation,
   network/Moonraker summary, theme and seed color, and a hardware summary.
   Everyday navigation uses Home, Spools, Print, Console, and System, with the
   rail E-STOP, hold-to-lock overlay, and display sleep/AOD controls. See
   [`docs/DEPLOY.md`](docs/DEPLOY.md) for the verified BusyBox init and boot-hook
   procedure.

### Non-Commercial Custom ROMs and Community Firmware

Non-commercial Custom ROM and community firmware packages may **freely bundle
official unmodified release binaries** with clear attribution (`MrScarl3t`),
this license, `THIRD_PARTY_LICENSES.md`, and intact `SHA256SUMS`. Modified,
third-party compiled, or competing binaries may not be published or
redistributed; OEM pre-installation or commercial distribution requires a paid
written commercial license.

- Drop-in static `armv7`, `aarch64`, and `mipsel` binaries (zero `DT_NEEDED`).
- Bundle `policy.cfg` presets and OEM installer flags for consistent behavior
  across images.
- BusyBox init script (`picoscreen.initd`) plus systemd service-hook examples
  and explicit `--config`, `--layout`, `--url`, `--fb`, and `--touch` flags.
- Verify with `sha256sum -c SHA256SUMS`, `file`, `readelf -d`, and
  `readelf -l`.

Integration details and examples are in
[`docs/OEM_GUIDE.md`](docs/OEM_GUIDE.md).

### Contributors

Forks and Pull Requests are welcome under the
[CONTRIBUTING.md](CONTRIBUTING.md) CLA, which grants `MrScarl3t` full
commercial relicensing ownership of accepted contributions. Local source
builds are for development and Pull Request testing only.

## Build Tiers

Exactly one tier is selected per build; the default is `eco`. Tiers 1-2 compile
with `zig cc -Oz`, tiers 3-5 with `-Os`; all production builds use static musl,
LTO, stripping, and zero `DT_NEEDED` entries.

| Tier | Best for | Motion | Remote TLS | Host 800x480 RSS | Resource contract |
| --- | --- | --- | --- | ---: | --- |
| `ultra-eco` | Smallest local-only panel | off | No | 2060 KiB | RSS <= 3.5 MiB |
| `eco` | Default first build; essential local panel | essential | No | 2092 KiB | RSS <= 5.0 MiB |
| `balanced` | Default full local experience | expressive | No | 2144 KiB | Strictly below ~15 MiB HelixScreen/GrumpyScreen RSS |
| `pro` | Balanced plus remote/TLS and advanced modules | expressive | Optional mbedTLS | 2236 KiB | Balanced modules plus optional TLS/advanced features |
| `full` | All modules, developer tools, 2 MiB thumbnail cache | expressive | Optional mbedTLS | 2248 KiB | Largest BSS for thumbnail/spool/history caches |

Host RSS is the median of three 5-second `picoscreen --headless-bench 5 --size
800x480` runs with the deterministic offline mock model (see
[`docs/BENCHMARKS.md`](docs/BENCHMARKS.md) for method and cross-build sizes).

## Building Locally and Contributing

Prerequisites: `cmake` (3.20+), `ninja`, `zig` (0.17.1 `zig cc` for cross
builds), `clang-format` (23.x), and `python3`. The host SDL2 simulator target
additionally needs SDL2 development files discoverable through `pkg-config`.

```sh
# Host eco build with tests
cmake -S . -B "$HOME/.cache/picoscreen-build/eco" -G Ninja \
  -DPS_TIER=eco -DPS_BUILD_TESTS=ON
cmake --build "$HOME/.cache/picoscreen-build/eco" --parallel
ctest --test-dir "$HOME/.cache/picoscreen-build/eco" --output-on-failure

# Optional SDL2 desktop simulator (when SDL2 is found by pkg-config)
cmake --build "$HOME/.cache/picoscreen-build/eco" --target picoscreen-sim --parallel

# Formatting and UI rule checks
clang-format -i path/to/file.c path/to/file.h
python3 scripts/check-ui-refs.py
scripts/ps-syntax.sh path/to/file.c
```

Cross builds use the CMake toolchains in `cmake/toolchains/` (for example
`armv7-musl.cmake`, `aarch64-musl.cmake`, `mipsel-musl.cmake`). Tests are
offline-only: they use fixtures, mocks, and loopback servers and never contact
real printers.

Local builds are for development and Pull Request testing only. **Official
binaries are distributed exclusively through GitHub Releases.** Forks and
Pull Requests are welcome; read [CONTRIBUTING.md](CONTRIBUTING.md) for PR rules
and the Contributor License Grant before opening a Pull Request.

## License Summary

PicoScreen is **source-available, not OSI-approved open source**, under the
[PicoScreen Source-Available License - All Rights Reserved](LICENSE).

| Allowed without a separate license | Restricted without written permission or a commercial license |
| --- | --- |
| View/read the source code | Publishing, hosting, or redistributing unofficial, modified, or third-party-compiled binaries |
| Fork on GitHub and build locally to test/develop Pull Requests | Distributing or operating competing forks or derivative UIs |
| Contribute Pull Requests under the CLA in `CONTRIBUTING.md` | Commercial use, resale, paid deployment, or OEM pre-installation |
| Install Official Release binaries unmodified for personal/end-user use | Removing copyright/license notices or `SHA256SUMS` |
| Bundle Official unmodified release binaries in **non-commercial** Custom ROM/community firmware with attribution, intact `SHA256SUMS`, and included notices | Using PicoScreen/OEM marks to imply endorsement |

Third-party MIT notices for LVGL, musl, and yyjson are in
[`THIRD_PARTY_LICENSES.md`](THIRD_PARTY_LICENSES.md). For commercial or
redistribution permission, contact the repository owner via their GitHub
profile (`MrScarl3t`) or open a repository issue.
