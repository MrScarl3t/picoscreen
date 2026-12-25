# PicoScreen Delivery Plan (final revision)

Status: active. This is the authoritative plan; milestone evidence goes in the
milestone reports referenced below. Supersedes earlier phase plans and the
`approved-plan.md` worktree-recovery plan.

## Product

PicoScreen is a native touchscreen control panel for Klipper/Moonraker printers,
implemented in pure C11 with LVGL 9.6 and locked `third_party/m3_factory/`
v1.5.0 Material 3 Expressive primitives (plus first-party widgets in
`src/ui/widgets/`). It is a universal adapter: one source tree, no
per-printer or per-board application builds, with runtime hardware and firmware
discovery. It targets small kiosk displays from 480x320 upward, runs
offline-first, and never requires a browser or cloud service.

Visual and interaction specifications are documented in
[M3E Catalog](M3E_CATALOG.md) and [Widget Guide](WIDGET_GUIDE.md). The historical
HTML prototype and captures are archived from the tree at `05f1d3b`.

## Non-negotiable constraints

- Offline-first tests. Every network path uses mocks/fixtures or loopback
  servers; tests and CI never contact a real printer.
- One single-threaded `poll()` loop owns input, LVGL ticks/timers, and
  non-blocking Moonraker I/O. UI reads immutable snapshots through bounded
  queues and emits typed intents; no shared mutable backend state.
- Explicit status/error enums at every layer. No C++ exceptions or RTTI, no
  unchecked allocation, no unbounded buffer, and no network operation without
  a deadline.
- Reconnect uses capped exponential backoff and re-subscribes; shutdown closes
  every descriptor and cancels pending operations. No detached workers.
- Read-only printer probes (`<centauri-ip>`) are allowed for development.
  Every mutation, file transfer, service change, and deploy stays behind
  explicit user approval (`/deploy-printer`).
- No capabilities, layouts, or performance numbers are invented. Unsupported
  firmware/hardware controls stay hidden through capability guards.
- Five mutually exclusive build tiers are fixed at M1. Optional modules exclude
  their tasks, buffers, assets, and dependencies when not selected.
- No `libuv`, `libhv`, `curl`, async runtime, FreeType, X11, or Wayland in the
  production path. mbedTLS is optional and compiled only for `pro`/`full`.
- List-driven code uses single-source X-macro registries (`widgets.def`,
  `screens.def`, `settings.def`). Source files stay cohesive and modular
  (zero mutual C-file call pairs; no fixed line cap). Every public header
  carries a 5-line contract comment.

## Tier contract (locked at M1)

Exactly one CMake tier is selected per build; no explicit selection uses the
default `eco`, and multiple selections are a configure-time error. Modules and
dependencies are conditioned on the tier at configure/compile time.

| Tier | Purpose | Motion | Remote TLS | Hard device ceiling |
| --- | --- | --- | --- | --- |
| `ultra-eco` | Smallest local-only panel | `off` | No | RSS <= 3.5 MiB |
| `eco` | Option 2: first build target; essential local panel | `essential` | No | RSS <= 5.0 MiB |
| `balanced` | Default full local experience | `expressive` | No | Strictly below existing alternatives (~15-20 MiB) RSS/CPU |
| `pro` | Balanced plus remote/TLS and advanced modules | `expressive` | Optional mbedTLS | Measured budget set at M6 |
| `full` | All modules, developer tools, Git updater | `expressive` | Optional mbedTLS | Measured budget set at M6 |

TLS and remote-connection code are absent from `ultra-eco`, `eco`, and
`balanced` artifacts.

## Build system and architecture

CMake + Ninja is the build entry point. Tiers 1-2 compile with `zig cc`
`-Oz`; Tiers 3-5 compile with `-Os`. Every production artifact uses static
`musl`, LTO, stripping, and must show zero `DT_NEEDED` entries. The SDL2 desktop
simulator is host-only, uses the host SDL2, and is not part of the production
artifact.

Acyclic module dependencies:

```
app  -> ui   -> third_party/m3_factory
app  -> ui   -> core
app  -> net  -> core
app  -> hal  -> core
src/probe -> net
```

| Module | Responsibility |
| --- | --- |
| `src/core` | Pure C11 domain types, snapshots, freshness, capabilities, typed intents/policy, layout schema, palette (`ps_ui_palette`), and safe `hw_guard` AST. No I/O. |
| `src/net` | Non-blocking raw POSIX sockets, minimal HTTP/1.1 and WebSocket, streaming `jsmn`/`yyjson` parsing into fixed structs, capability introspection, reconnect. |
| `src/hal` | Runtime framebuffer/input/backlight discovery, RGB565/BGR565/XRGB8888 conversion, touch calibration, host SDL2 adapter. |
| `src/ui` | Screens, first-party widgets in `src/ui/widgets/`, palette/m3 bridge (`ps_ui_m3`), PNG writer (`ps_ui_png`), layout rendering, `lv_subject` bindings. |
| `third_party/m3_factory` | Locked Material 3 Expressive 1.5.0 core and templates (`third_party/m3_factory.sha256`); upstream PR workflow. Retired `libs/m3e/` is gone. |
| `src/app` | Tier/module selection, configuration, single `poll()` owner, bounded snapshot/intent queues, simulator wiring. |
| `src/probe` | Read-only CLI diagnostics; no mutating endpoints. M1. |

The network owner publishes immutable `PrinterSnapshot` values; `ui` renders
the latest snapshot and emits `Intent`; `core` validates each intent against
capabilities, operating bounds, tier policy, and snapshot freshness before one
transport attempt. Queues and parsers have fixed upper bounds. UI state uses
native `lv_subject`/`lv_observer` bindings; screens do not poll or copy state
manually.

## Vendored Material 3 Expressive library (`third_party/m3_factory`)

`third_party/m3_factory/` contains upstream Material 3 Expressive 1.5.0 `core/`
(themes, HCT dynamic color, motion, depth, shape, typography, fonts, symbols,
ripple, focus/IME hooks) and the 53 enabled `templates/` (`m3_tpl_*`), pinned
by `third_party/m3_factory.sha256` and kept strictly read-only. Bugs or parity
fixes go upstream in standalone `m3_factory` first, then re-vendor in a
dedicated `chore(m3_factory): vendor ...` commit with `--update-m3-lock`.
PicoScreen-specific composition lives in `src/ui/ps_ui_m3.{c,h}` and
`src/ui/widgets/` (`ps_ui_button/card/nav/inputs/modal/viz`, `ps_viz_mesh`,
`ps_viz_spool`, `ps_temp_dialog`). The pure-C palette/contrast math lives in
`src/core/ps_ui_palette.{c,h}`; RGB565 PNG output lives in
`src/ui/ps_ui_png.{c,h}`.

Screens and widgets compose `third_party/m3_factory/` templates or
`src/ui/widgets/` helpers through `ps_ui_m3` and bind through `lv_subject`.
`src/ui/` (including screens and widgets) enforces zero raw
`lv_obj_set_style_*` calls and zero 6-digit hex literals outside shrink-only
legacy caps (currently empty); direct style calls, duplicated colors, or copied
layout constants are review failures.

## Universal adapter contract

Build matrix is strictly `ISA x Tier`, never printer model x application:

- ISA: `armv7` (`arm-linux-musleabihf -mcpu=generic+v7a`), `aarch64`
  (`aarch64-linux-musl`), `mipsel` (`mipsel-linux-musleabi`), plus `x86_64`
  host development, simulator, and snapshots. An ISA is claimed supported only
  after a real build and test.
- Tier: the five configurations above. All tiers use the same source and
  runtime discovery; capabilities remove UI, not correctness.
- No printer-specific `#ifdef` branches. Behavior differences come from runtime
  capability and hardware discovery.
- Production builds: CMake toolchain files select `zig cc`, static `musl`,
  `-Oz`/`-Os`, LTO, and stripping. No runtime interpreter or shared library
  dependency is accepted without explicit evidence.

Runtime discovery, with safe fallback and diagnostics:

- Displays: enumerate `/dev/fb*`; read geometry, stride, and pixel format;
  output RGB565, BGR565, or XRGB8888 scanlines through LVGL's Linux framebuffer
  integration without X11/Wayland.
- Touch: enumerate `/dev/input/event*` through evdev; identify absolute touch
  devices and apply persisted 5-point calibration; support recalibration and
  rotation.
- Backlight: enumerate `/sys/class/backlight/*`; clamp brightness and tolerate
  missing/permission-denied controls.
- Firmware: `/server/info`, `/printer/info`, `/printer/objects/list`, and
  `configfile` establish Moonraker/Klipper/Kalico objects, heaters, tools,
  probes, mesh, input shaper, MPC, fans, MMU/AFC, and Spoolman support.
  Runtime inventory wins over model-name assumptions.

## LVGL, layout, theme, and template parity

- LVGL 9.6 uses `LV_COLOR_DEPTH 16` (RGB565), a 1/10-screen partial draw buffer,
  `LV_USE_LINUX_FBDEV`, and `LV_USE_EVDEV`. FreeType is disabled; fonts and
  alpha-8 icons are pre-baked, subsetted static bitmaps selected per tier.
- `layout.toml` can reorder, move, swap, toggle, and resize screens/widgets.
  Safe `hw_guard` AST expressions reference discovered hardware, firmware
  capabilities, tier, and module flags; invalid guards fail closed and hide the
  widget. No arbitrary script execution.
- `picoscreen.cfg` remains the compatibility/import path for existing panel
  settings. Unknown keys are preserved where practical; secrets are never
  written to snapshots or logs.
- Material 3 Expressive uses HCT dynamic color and the first-party tonal
  palette generator (`src/core/ps_ui_palette`) with `ps_ui_m3` style bridges
  for global `lv_style_t` role tokens, dark/light roles, and checked contrast.
- `ps_ui_m3` uses the vendored `m3_factory` motion curves (underdamped Spatial
  and critically damped Effects springs) as custom `lv_anim_path_cb_t` curves.
  Policies are `off` (`ultra-eco`), `essential` (`eco`), and `expressive`
  (`balanced`-`full`). Reduced-motion always wins over expressive motion.
- Reference breakpoints: `480x320`, `532x300`, `800x480`, `1024x600`,
  `480x800`, `720x720`. Layouts use proportional constraints and 48 px minimum
  touch targets, not printer-specific screens.
- The built-in SDL2 desktop simulator mirrors the HTML Dev Toolbar and drives
  deterministic demo state. Headless framebuffer snapshot tests use the same
  UI/core code without SDL2, Xvfb, or a physical display.

HTML parity backlog mapped to milestones:

| Reference capability | Milestone | Tier/module behavior |
| --- | --- | --- |
| Home, navigation, responsive tiles, all six breakpoints | M2 | All tiers |
| Desktop Simulator Dev Toolbar and deterministic demo flows | M2 | Host/dev builds; no production dependency |
| M3E tokens, HCT seeds, spring motion settings, component gallery | M2 | Motion policy by tier |
| `layout.toml` editor model and `picoscreen.cfg` import | M2 | All tiers; guarded widgets fail closed |
| Console and Tune screens | M2 shell, M3 live, M4 commands | All tiers; command buttons capability-gated |
| Calibrate: 2D bed mesh, probe/sheets, PID | M3 read-only, M4 actions | All capable printers; actions require confirmation |
| 3D bed mesh and Input Shaper visualization | M4 | `balanced` and above; 2D/table fallback below |
| Kalico MPC controls | M4 | Only when runtime inventory reports MPC |
| Spools, multi-tool, AFC/MMU, Spoolman | M5 | Optional modules; hidden when absent/unselected |
| Files, queue/history, camera and remaining System groups | M5 | Capability/module-gated |
| Git updater, `Dev`/`cfg` panel | M6 implementation, M7 packaging | `full` only; updates gated and never during a print |

## Documentation standards

These documents are maintained at every milestone and kept concise:

- `docs/ARCHITECTURE.md`: module graph, ownership, `poll()` loop, tier/dependency
  rules, and data flow.
- `docs/M3E_CATALOG.md`: vendored `m3_factory` 1.5.0 core/templates, lock and
  upstream workflow, first-party `src/ui/widgets/` APIs, palette/PNG modules,
  motion/token variants, and snapshot evidence.
- `docs/WIDGET_GUIDE.md`: how to add a screen/widget/setting through X-macro
  registries, `lv_subject` binding rules, and review checklist.
- Every public `.h` file starts with a 5-line contract: purpose, ownership,
  thread/reentrancy assumptions, allocation/lifetime rules, and related module.

## Milestones

### M1 - Tier contract and read-only non-blocking foundation (eco first)

Deliverables:

- CMake/Ninja workspace, five mutually exclusive tiers with `eco` as the first
  and default target, `zig cc`/static `musl` toolchain files, `-Oz`/`-Os`, LTO,
  strip, and reproducible build metadata.
- `core`: fixed-width C11 domain types, `PrinterId`, `PrintState`,
  `HeaterState`, `PrinterSnapshot`, 2 s freshness, capability model, explicit
  status enums, and bounded containers. No I/O.
- `net`: non-blocking raw POSIX socket HTTP/1.1 client driven by `poll()`,
  connect/read/write/overall deadlines, bounded responses, `server_info()` and
  `query_objects()`. Streaming `jsmn`/`yyjson` parsing into fixed structs; no
  async/network framework and no TLS in local-only tiers.
- `src/probe`: URL from argv or `PICOSCREEN_MOONRAKER_URL`, loopback default,
  read-only requests only, sanitized output.
- Deterministic fixtures and POSIX loopback tests for status, malformed and
  chunked responses, fragmentation, disconnects, and timeouts.
- Initial X-macro registry contract and 5-line public-header contracts.

Exit criteria: host `eco` configure/build/tests pass in WSL with warnings as
errors; tier conflicts fail at configure time; dependency/link inspection proves
no `curl`/`libuv`/`libhv`/TLS in the artifact and zero `DT_NEEDED` for static
production builds; no test contacts a printer. Cross ISA support is claimed only
for targets that build and inspect successfully.

### M2 - Material 3 components, LVGL 9.6, universal display/input, simulator, and layout engine

M2 is split into two independently verifiable sub-milestones; each is committed
only after `/check` passes.

#### M2a - Foundation

- Capture HTML reference screenshots from the prototype (home, temp-modal,
  print-files, print-active, console, system) at `800x480` dark/light plus
  `532x300`, `480x320`, `480x800`, and `720x720` dark.
- Vendor and configure LVGL 9.6 with `LV_COLOR_DEPTH 16`, 1/10-screen partial
  draw buffer, `lv_subject`/`lv_observer`, no FreeType/SVG/blur.
- Build the initial standalone component library (retired in Phase 3D; current
  UI composes locked `third_party/m3_factory` plus `src/ui/widgets/`) with
  tokens, motion, buttons, cards, nav, progress, modal, inputs, and viz; ship
  gallery and headless RGB565 snapshots in Dark and Light modes.
- Publish `docs/M3E_CATALOG.md` with the component surface.

#### M2b - Application UI

- Implement framebuffer pixel formats, touch discovery plus 5-point calibration,
  backlight discovery, and the host SDL2 adapter in `hal`.
- Implement Home and screen shells, the SDL2 Dev Toolbar, `layout.toml`,
  `hw_guard`, and `picoscreen.cfg` import against the reference HTML.
- Add headless framebuffer snapshot tests at all six breakpoints.

Exit criteria: first-party snapshot matrices inspected; LVGL configuration
and dependency inspection prove the required memory/display constraints;
config/guard, calibration, and pixel-conversion tests pass; screens contain no
raw style calls or duplicated tokens; no device claim without an on-device
render.

UI milestones close only with captured HTML reference screenshots and
side-by-side LVGL RGB565 diffs reviewed at every claimed breakpoint.

### M3 - Live session, lightweight WebSocket, and introspection

- Extend the same single-threaded `poll()` loop with non-blocking WebSocket
  framing, subscriptions, partial-update merging, eventtime handling, bounded
  queues, capped reconnect/backoff, re-subscribe, and clean shutdown.
- Add `/printer/objects/list` and `configfile` introspection for
  Klipper/Kalico capabilities. Live mode remains read-only.
- Console/Tune/Calibrate read-only views consume snapshots; absent objects hide
  controls. Optional mbedTLS is compiled only for `pro`/`full` remote profiles.

Exit criteria: loopback tests cover fragmented frames, malformed input,
disconnect/reconnect, backpressure, timeouts, and shutdown; link inspection
proves TLS is absent from local-only tiers; live printer probing is manual and
read-only.

### M4 - Typed controls, authorization, and calibration parity

Status: implemented for command intents and authorization. Typed intents,
`ps_cmd` encoding, generator-bound validation, single-flight submission, and
mock-only loopback tests are in place. Calibration views (bed mesh, Input
Shaper, Probe/Sheets, PID, MPC) remain follow-up work in this milestone.

- Typed intents for Console/Tune, home/move/extrude, heaters, fans/lights,
  print start/pause/resume/cancel, and emergency stop.
- Capability and `hw_guard` gating, operating bounds, single-use generation
  binding, 2 s freshness, mandatory confirmation, and no retry after an
  uncertain submission.
- Remaining: complete bed-mesh 2D/3D, Input Shaper, Probe/Sheets, PID, and
  Kalico MPC views with tier-appropriate rendering and no invented controls.

Exit criteria: mock-only tests cover encoding, authorization, stale/read-only
rejection, uncertain outcomes, and unsupported capabilities. No live command
execution without explicit approval.

### M5 - Files, spools, modules, and remaining template parity

- Capability-gated file browser, queue/history, remaining System groups, and
  optional camera modules with bounded caches and lazy media work.
- Spools, multi-tool, AFC/MMU, and Spoolman support from runtime inventory;
  unselected modules contribute no event sources, buffers, assets, or code.
- Treat filenames, G-code, metadata, and camera responses as untrusted.

Exit criteria: fixture tests cover absent capabilities and malformed metadata;
module-exclusion link/size checks pass; reference-template parity is reviewed at
every breakpoint.

### M6 - Tier hardening, measured performance, and full-tier tools

- Enforce tier dependency/asset budgets and implement `full`-only Git updater
  plus `Dev`/`cfg` panel. Updates require confirmation and never run during a
  print; packaging/rollback is completed in M7.
- Measure host first, then real devices, using the same commit, scenario, and
  sampling method. Record median and peak RSS plus average/peak CPU during a
  10-minute Home idle and a 5-minute scripted interaction run.

Acceptance roofs (device measurements, not host estimates):

- `ultra-eco`: RSS <= 3.5 MiB in both scenarios.
- `eco`: RSS <= 5.0 MiB in both scenarios.
- `balanced`: RSS and CPU strictly below **existing alternatives** measured on
  the same device, OS, display, scenario, and sampling window.
- If a competitor or device cannot be measured, the corresponding acceptance
  remains unverified; no estimated comparison may be presented as a pass.

### M7 - Reproducible ISA x Tier releases

- Reproducible static `musl` artifacts for validated `armv7`/`aarch64`/`mipsel`
  targets and all supported tiers from one commit using `zig cc`, `-Oz`/`-Os`,
  LTO, and stripping.
- Include version/tier/ISA/commit/checksum metadata, installer,
  config-preserving upgrade, verified update, known-good rollback, and
  isolated-root failure tests. Prefer CI artifacts; never compile on a
  low-memory printer host.
- Never update during a print. Publishing, transferring, and deploying require
  explicit approval.

### M8 - Hardware and competitor qualification (gated)

- Qualify framebuffer formats, touch/calibration/rotation, backlight, thermal
  behavior, startup, and long-run stability on each claimed display class.
- Repeat the M6 resource protocol on physical devices, including the
  comparison against existing alternatives for `balanced`; record raw
  evidence.
- Deploy only through `/deploy-printer`, step by step, with backup, checksum,
  health check, and tested rollback. M1-M7 host evidence never substitutes for
  this qualification.

### M8b - Elegoo Centauri Carbon 2 qualification

- Deployed `armv7` `balanced` (`sha256 ee317b62...a3c70dc`, 820752 bytes) to
  `/user-resource/picoscreen`; `install.sh --upgrade --yes` and
  `--rollback --yes` were both exercised on the device and the service
  restarted after each.
- Live Moonraker: the app holds an ESTABLISHED socket to
  the local Moonraker endpoint (`/proc/net/tcp` inode match), `/server/info` reports
  `websocket_count` 2, and the Home screen shows tool/bed values that match
  `/printer/objects/query` (TO 24 C, Bed 19 C vs `heater_bed` 19.13 C).
- Kalico/Cosmos discovery: `mcu.app = Kalico`,
  `mcu_version v2026.11.00-44-g122c70c8c`, 126 printer objects (the >64
  handling path is exercised).
- Display: `ps_fbdev_set_blank()` unblanks at open, power OFF blanks the panel
  and zeroes the backlight, wake restores both; `[display] dim_level: 40`
  replaces the hardcoded 20 % dim. Measurements and the full symptom/cause
  write-up are in `docs/BENCHMARKS.md` (M8b).
- Host switchers: `scripts/switch-printer-ui.sh` (`pico|grumpy|status`, SSH by
  default, `--local` on the printer) and the Windows wrappers
  `scripts/switch-printer-ui.ps1` / `.bat`.
- Firmware finding: this image's `config-manager` accepts `screen_ui` only from
  a fixed vendor allowlist of stock touchscreen UIs, so `gui-switcher` cannot
  select `picoscreen`. `packaging/picoscreen-switch.sh enable` still starts the
  service but leaves `screen_ui` at its previous value. PicoScreen is therefore
  started by `/etc/init.d/picoscreen`; boot persistence needs the vendor
  allowlist extended or a separate boot hook. Both switch paths report this
  instead of pretending the setting took effect.

## Verification commands

Run in WSL with Linux-native build directories (see
`README.md`):

```
cmake -S . -B "$HOME/.cache/picoscreen-build/eco" -G Ninja -DPS_TIER=eco -DPS_BUILD_TESTS=ON
cmake --build "$HOME/.cache/picoscreen-build/eco" --parallel
ctest --test-dir "$HOME/.cache/picoscreen-build/eco" --output-on-failure
clang-format --dry-run --Werror $(git ls-files '*.c' '*.h' '*.cpp')
bash scripts/package-releases.sh   # M7: 15 ISA x tier bundles + SHA256SUMS
```

Compiler warnings are errors: `-Wall -Wextra -Werror` (plus project warnings).
`/check` runs the equivalent gates with trimmed output. Tier/link/dependency
checks start at M1; LVGL configuration and snapshot checks are added in M2. A
milestone closes only when its exit criteria and these gates pass at the same
commit.

## Read-only printer policy

Allowed without extra approval (minimal, deliberate, sanitized):

- Moonraker `GET` endpoints: `/server/info`, `/printer/info`,
  `/printer/objects/query`, `/printer/objects/list`, `/machine/system_info`.
- Non-mutating SSH: `uptime`, `free -h`, `systemctl status <service>`, `ls`,
  `stat`, `cat` of non-secret config, checksum reads.

Gated behind explicit approval per command: every `POST`/`PUT`/`DELETE`, G-code
or calibration action, file transfer/write, service change, reboot/shutdown,
update, deploy, or rollback.

Never: contact the printer from tests, CI, or unattended jobs; print tokens/API
keys; mutate state during a print.

## M20 final measured status

- On Elegoo Centauri Carbon 2 armv7/balanced (532x300, live Moonraker): final idle awake
  CPU ~1.2–1.8% (M19 final sample 1.40%, 7 jiffies / 5 s), VmRSS ~2.5 MiB /
  PSS ~2.5 MiB (M19 2544/2532 kB), 1 thread; M10 0-FPS blanked mode remains
  ~0.9% or better with `FBIOBLANK` + framebuffer clear; adaptive touch cadence
  is 16 ms event-mode with 500 ms idle cap and change-gated model updates.
- `yyjson` is the single JSON parser; LVGL/LVGL partial draw, bounded caches,
  and tier source stripping are locked by `tier_strip`/`release_pkg` tests.
- `mipsel`, `aarch64`, `armv7` are all built and verified in the 15-bundle
  static musl release matrix (no `DT_NEEDED`, no `INTERP`, stripped).
- 3D mesh/Input Shaper use bounded 9x9 mesh data with table/2D fallback.
- Authentication secrets stay outside the repository and logs; Elegoo Centauri Carbon 2 uses a
  local plaintext Moonraker connection, while optional mbedTLS HTTPS is
  compile-gated for `pro`/`full` and WSS is rejected rather than downgraded.

## Open decisions

- `jsmn` versus `yyjson` is selected at M1 from fixed-structure parsing tests,
  code size, and RSS; only one JSON parser enters a tier artifact. (Resolved:
  `yyjson`.)
- Exact LVGL object/cache budgets and optional mbedTLS configuration are
  finalized from measurements, not guesses. (Resolved: bounded tier caches,
  optional `PS_HAVE_MBEDTLS` detection, honest unsupported fallback.)
- `mipsel` toolchain support remains unclaimed until the cross-build and a
  device artifact are verified. (Resolved: all 15 bundles cross-built; no
  `mipsel` device qualification claimed.)
- 3D mesh/Input Shaper rendering budgets are finalized at M4 from measurements,
  with 2D/table fallback preserved. (Resolved: bounded mesh points 9x9.)
- Authentication storage is decided at M3; secrets never enter the repository,
  snapshots, fixtures, or logs. (Resolved: no secret storage in repo; env/token
  only at runtime.)
