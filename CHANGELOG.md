# Changelog

All notable changes to PicoScreen are documented in this file.

## v0.0.32

- Migrate the UI stack to vendored `m3_factory` v1.5.0 (upstream `72245db`),
  wiring theme-preserve installation, motion suspension, and resize fixes.
- Remove bundled Montserrat, keep a symbol-only fallback, and trim Roboto
  opt-outs plus an unused font to reduce binary and UI heap footprint.
- Address T31, UI, and audit findings; stop ultra-eco thumbnail fetches when
  the tier has no thumbnail cache slots; scope UI navigation checks by tier.
- Hardware QA passed on Elegoo Centauri Carbon 2 (0.5663% idle CPU, 2112 kB
  VmRSS) and Creality K1 Max (0.6997% settled CPU, 2484 kB VmRSS), including
  sleep/wake, AOD, glyph, overlay, and repaint checks.

## v0.0.27

- Confirm Reprint Last, show shorter Home statuses, and group saved printer
  profiles ahead of connection details.
- Simplify Spools and Print controls with a compact spool view selector,
  file counts, queue clearing, History reprint, and USB list refresh.
- Add temperature shortcuts to Active Print and improve thumbnail contrast,
  compact tuning labels, and locked-control feedback.
- Add console log controls and macro search, confirm risky macros, and move
  Kalico MPC presets to Calibrate.
- Group Display and Safety settings, show build and firmware details in
  About, and explain when software updates must wait for an idle printer.
- Improve modal actions, explain offline setup, and confirm disabling
  Developer Mode.

## v0.0.26

- Refresh Software Updates automatically when Moonraker finishes checking.
  Show the busy state and offer Update All when multiple updates are pending.
- Put connection details and Wi-Fi actions first on the Network page. Move
  address and DNS configuration into a separate expandable section.
- Group the System hub by task and use distinct icons for Printers, Host
  Health, About and Help.
- Use tonal cards, an icon-only active navigation highlight and full-screen
  modal scrims. Improve light-theme card contrast and dialog close controls.
- Improve compact Home labels, temperature legends, spool badges and print
  toolbar spacing. Fix fault-message dashes, the initial layer preview, the
  lock overlay and bed mesh rendering.

## v0.0.25

- Add five languages for setup, navigation, display and safety settings, and
  print controls, using translations compiled into the executable.
- Show a 3DBenchy thumbnail in the native browser demo and add an inline
  display with repeating simulated print progress.

## v0.0.24

- Show layer progress and the finished part preview during printing. Full
  motion adds an animated reveal on supported tiers.
- Offer Moonraker File Manager access to the user-editable PicoScreen config.
  Keep OEM-hidden configuration private.
- Publish versions below 0.1.0 as GitHub prereleases, including Stable channel
  builds.
- Add an interactive Pages site with the latest published build and a
  3DBenchy layer playback demo.

## v0.0.23

- Show a restart notice in Software Updates when the installed ZIP build
  differs from the running PicoScreen build.
- Move the registration lock outside Moonraker's watched config directory,
  detect both GrumpyScreen init paths, and warn when the selected PicoScreen
  channel differs from the Stable ZIP channel. Allow switching explicitly.
- Give Home graph labels more room, suppress startup zero samples, improve
  dark thumbnail contrast, and give Chamber its own enclosure icon.

## v0.0.22

- Register PicoScreen's Stable ZIP updater in Moonraker configs that use
  includes. Stable updates are available through Moonraker-compatible web
  interfaces and PicoScreen, with configuration and OEM policy preserved.
- Clarify Beta and Nightly behavior in Software Updates and document
  restart behavior on systemd and BusyBox/init.d.

## v0.0.21

- **Display and files.** Added physical UI scaling for 532×300 and 800×480
  panels, an Auto-Fit file grid with search and sorting, transparent 3D previews,
  and file-type badges. Persistent device profiles and cached capabilities let
  the UI show supported controls before Moonraker refreshes.
- **Memory.** Against `1832ef1`, the host Balanced Release ELF uses 22.6% less
  static RAM in `.bss` (1,552,648 → 1,201,248 B, down 351,400 B).
  `.text` shrank 13.3% (758,069 → 656,982 B, down 101,087 B) and `.rodata`
  shrank from 441,210 to 439,066 B.
- **Thumbnail heap.** In `test_ui`, LVGL heap at 532×300 dropped 7.0% in use
  (91,040 → 84,648 B) and 3.8% at peak (151,936 → 146,160 B). At 800×480,
  it dropped 7.0% in use (91,128 → 84,760 B) and 4.0% at peak
  (139,496 → 133,952 B). On-device RSS and CPU measurements predate Wave 4.
  The last verified RSS was 1,040 kB on ARMv7 (Elegoo Centauri Carbon 2) and 2,256 kB on MIPSLE
  (Creality K1 Max).
- **Smaller ARMv7 binaries.** Compared with `fde3539`, stripped static
  `eco` is 3.2% smaller (1,322,304 → 1,280,400 B, down 41,904 B) and
  `balanced` is 3.3% smaller (1,407,504 → 1,361,360 B, down 46,144 B).
- **Security and reliability.** Hardened E-STOP and command lifetimes against
  use-after-free, strengthened self-update SHA-256 verification and atomic
  staging against TOCTOU races, and tightened OEM policy enforcement. Malformed
  spool JSON returns `PS_ERR_PROTOCOL`. Source archives can set
  `PS_BUILD_COMMIT`, Nightly settings persist, and file writes share the
  atomic implementation in `core/ps_file_atomic.[ch]`.
- **Release packages.** Added reproducible static musl bundles with SBOMs
  and updated compliance, safety, privacy, and security documentation.
- **Code cleanup.** The Wave 4 snapshot contains 34 commits since `v0.0.1`
  (515 files, +38,901 / −21,610 lines). Mutual C-file call cycles fell from
  22 to 0 in production and 31 to 0 in tests. All 275 production C files and
  all `tests/*.c` files are at most 300 lines, 171/171 headers have contracts,
  the banned-function scan found 0 hits, and all 406 UI assertions were
  preserved. Removed dead code.
- **Offline verification.** Balanced Release, Debug ASan/UBSan, and OEM-locked
  Balanced Release each passed 41/41 tests. Eco Release with `release_pkg`
  passed 42/42 and produced byte-identical archives. UI references reported
  `RESULT: 0 failed`.

Stable releases use SemVer `MAJOR.MINOR.PATCH` with values from 0 to 999999
per segment. Patches cover small fixes and tweaks, minors add features, and
majors mark breaking changes. Nightly is the daily build channel.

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
