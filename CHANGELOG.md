# Changelog

All notable changes to PicoScreen are documented in this file.

## Unreleased

- Added full physical `dp` scaling: 532×300 3.5" panels render at 100% and
  800×480 rotated 4.3" panels at 124%, scaling typography, spacing, icons,
  touch targets, and the file grid together.
- Added smart file browser layouts including the Auto-Fit 3×2 grid, search and
  sort, transparent 3D previews, and file-type badges.
- Added persistent device profiles (`device.cfg`) and cached printer
  capabilities for instant capability-gated UI before live Moonraker refresh.
- Added OEM policy controls (`policy.cfg`), installer flags
  `--oem-disable-dev`, `--oem-hide-cfg`, and `--oem-policy`, and compile-time
  `PS_OEM_LOCK_DEV`.
- Reduced memory use by moving thumbnail buffers out of the LVGL heap into
  bounded libc allocations; verified 1040 kB VmRSS on armv7 and 2256 kB VmRSS
  on mipsel with 0 runtime dependencies.
- Added compliance, safety, privacy, and security documentation plus SBOM and
  reproducible release metadata for static `musl` bundles.

## v0.0.1

- Initial source-available release.
- Pure C11 + LVGL 9.6 Material 3 Expressive UI with the standalone `libs/m3e`
  component library.
- Raw non-blocking POSIX Moonraker HTTP/WebSocket client in one `poll()` loop
  with bounded JSON parsing, reconnect backoff, and runtime capability
  discovery.
- Adaptive refresh (up to 60 FPS active, ~2 FPS idle, 0 FPS blanked), 0 runtime
  dependencies, and static `musl` builds for armv7, aarch64, and mipsel.
- 3D previews, bed mesh, temperature graphs, console, tune/calibration,
  Spools/Spoolman, and capability-gated camera, dryer, USB, chamber, and
  MMU/AFC surfaces.
