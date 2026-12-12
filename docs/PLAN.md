# PicoScreen Delivery Plan (final revision)

Status: active. This is the authoritative plan; milestone evidence goes in the
milestone reports referenced below. Supersedes earlier phase plans and the
`approved-plan.md` worktree-recovery plan.

## Product

PicoScreen is a native touchscreen control panel for Klipper/Moonraker printers,
built in Rust with a Slint software-rendered UI. It is a universal adapter: one
source tree, no per-printer or per-board application builds, with runtime
hardware and firmware discovery. It targets small kiosk displays from 480x320
upward, runs offline-first, and never requires a browser or cloud service.

Visual and interaction authority:
`docs/reference/html/PicoScreen_V1_Pre20_simple_temp-v2.html`.

## Non-negotiable constraints

- Offline-first tests. Every network path uses mocks/fixtures or loopback
  servers; tests and CI never contact a real printer.
- One dedicated session thread per printer. UI reads immutable snapshots over a
  bounded channel and emits typed intents; it never shares mutable backend
  state or performs network I/O.
- Typed errors at every layer. `unwrap`/`expect` only in tests. Every network
  call has a timeout and a bounded response size.
- Reconnect uses capped exponential backoff and re-subscribes; shutdown cancels
  the session thread. No detached workers.
- Read-only printer probes (`192.168.178.141`) are allowed for development.
  Every mutation, file transfer, service change, and deploy stays behind
  explicit user approval (`/deploy-printer`).
- No capabilities, layouts, or performance numbers are invented. Unsupported
  firmware/hardware controls stay hidden through capability guards.
- Five mutually exclusive build tiers are fixed at M1. Optional modules exclude
  their tasks, buffers, assets, and dependencies when not selected.
- No Tokio, Reqwest, or Rustls in the baseline network path. No FreeType, X11,
  Wayland, or runtime font/icon loading in the Slint path.

## Tier contract (locked at M1)

Exactly one Cargo tier feature is selected per build; selecting none uses the
default `eco`, selecting more than one is a compile-time error. Tier features
are declared in `ps-app` and forwarded to dependency crates.

| Tier | Purpose | Motion | Remote TLS | Hard device ceiling |
| --- | --- | --- | --- | --- |
| `ultra-eco` | Smallest local-only panel | `off` | No | RSS <= 5 MiB |
| `eco` | First build target; essential local panel | `essential` | No | RSS <= 8 MiB |
| `balanced` | Default full local experience | `expressive` | No | Strictly below HelixScreen and GrumpyScreen RSS/CPU |
| `pro` | Balanced plus remote/TLS and advanced modules | `expressive` | Yes | Measured budget set at M6 |
| `full` | All modules, developer tools, Git updater | `expressive` | Yes | Measured budget set at M6 |

TLS is compiled only for `pro`/`full` remote connections. `ultra-eco`, `eco`,
and `balanced` contain no TLS dependency or remote-connection code.

## Architecture

Cargo workspace with acyclic dependencies:

```
ps-app  -> ps-ui        -> ps-core
ps-app  -> ps-moonraker -> ps-core
ps-app  -> ps-hal       -> ps-core
ps-probe -> ps-moonraker
```

| Crate | Responsibility |
| --- | --- |
| `crates/ps-core` | Pure domain types, snapshot freshness, capability model, typed intents/policy, layout schema and safe `hw_guard` evaluation. No I/O. |
| `crates/ps-moonraker` | Blocking `std::net::TcpStream`, minimal HTTP/1.1, lightweight WebSocket (M3), wire DTOs, capability introspection, reconnect. No async runtime. |
| `crates/ps-hal` | Runtime framebuffer/input/backlight discovery, pixel conversion, touch calibration. No printer knowledge. |
| `crates/ps-ui` | Stripped Slint components, Material 3 Expressive theme, layout renderer, headless RGB565 snapshots. |
| `crates/ps-app` | Tier selection, config loading, session-thread ownership, bounded snapshot/intent channels, simulator, profile/module activation. |
| `crates/ps-probe` | Read-only blocking CLI diagnostics; no mutating endpoints. |

Data flow: the session thread publishes immutable `PrinterSnapshot` values;
`ps-ui` renders the latest snapshot and emits `Intent`; `ps-core` validates each
intent against capabilities, operating bounds, tier policy, and snapshot
freshness before the session thread performs one transport attempt.

## Universal adapter contract

Build matrix is `ISA x Tier`, never printer model x application:

- ISA: `armv7` hard-float, `aarch64`, `mipsel` (plus `x86_64` host development
  and snapshots). An ISA is claimed supported only after a real build and test.
- Tier: the five features above. All tiers use the same source and runtime
  discovery; capabilities remove UI, not correctness.

Runtime discovery, with safe fallback and diagnostics:

- Displays: enumerate `/dev/fb*`; read geometry, stride, and pixel format;
  output RGB565, BGR565, or XRGB8888 scanlines without an X11/Wayland server.
- Touch: enumerate `/dev/input/event*`; identify absolute touch devices and
  apply persisted 5-point calibration; support recalibration and rotation.
- Backlight: enumerate `/sys/class/backlight/*`; clamp brightness and tolerate
  missing/permission-denied controls.
- Firmware: `/server/info`, `/printer/info`, `/printer/objects/list`, and
  `configfile` establish Moonraker/Klipper/Kalico objects, heaters, tools,
  probes, mesh, input shaper, MPC, fans, MMU/AFC, and Spoolman support.
  Runtime inventory wins over model-name assumptions.

## Layout, theme, and template parity

- `layout.toml` can reorder, swap, toggle, and resize screens/widgets. Safe
  `hw_guard` expressions reference discovered hardware, firmware capabilities,
  tier, and module flags; invalid guards fail closed and hide the widget.
- `picoscreen.cfg` remains the compatibility/import path for existing panel
  settings. Unknown keys are preserved where practical; secrets are never
  written to snapshots or logs.
- Material 3 Expressive uses HCT palettes generated from a dynamic color seed,
  with dark/light roles and checked contrast. Spatial and Effects springs have
  three policies: `off` (`ultra-eco`), `essential` (`eco`), and `expressive`
  (`balanced`-`full`). Reduced-motion always wins over expressive motion.
- Reference breakpoints: `480x320`, `532x300`, `800x480`, `1024x600`,
  `480x800`, `720x720`. Layouts use proportional constraints and 48 px minimum
  touch targets, not printer-specific screens.

HTML parity backlog mapped to milestones:

| Reference capability | Milestone | Tier/module behavior |
| --- | --- | --- |
| Home, navigation, responsive tiles, all six breakpoints | M2 | All tiers |
| Desktop Simulator dev toolbar and deterministic demo flows | M2 | Host/dev builds; no production dependency |
| Material 3 themes, HCT seeds, spring motion settings | M2 | Motion policy by tier |
| `layout.toml` editor model and `picoscreen.cfg` import | M2 | All tiers; guarded widgets fail closed |
| Console and Tune screens | M2 shell, M3 live, M4 commands | All tiers; command buttons capability-gated |
| Calibrate: 2D bed mesh, probe/sheets, PID | M3 read-only, M4 actions | All capable printers; actions require confirmation |
| 3D bed mesh and Input Shaper visualization | M4 | `balanced` and above; 2D/table fallback below |
| Kalico MPC controls | M4 | Only when runtime inventory reports MPC |
| Spools, multi-tool, AFC/MMU, Spoolman | M5 | Optional modules; hidden when absent/unselected |
| Files, queue/history, camera and remaining System groups | M5 | Capability/module-gated |
| Git updater, `Dev`/`cfg` panel | M6 implementation, M7 packaging | `full` only; updates gated and never during a print |

## Milestones

### M1 - Tier contract and read-only blocking foundation

Deliverables:

- Cargo workspace, `Cargo.lock`, workspace lints, and the five mutually
  exclusive tier features with `eco` as first/default build target.
- `ps-core`: `PrinterId`, `PrintState`, `HeaterState`, `PrinterSnapshot`, 2 s
  freshness, capability model, validation errors. No I/O.
- `ps-moonraker`: blocking `TcpStream` HTTP/1.1 transport with read/write and
  overall deadlines, bounded responses, typed errors, `server_info()` and
  `query_objects()`. No Tokio, Reqwest, Rustls, or async trait runtime.
- Deterministic fixtures and std `TcpListener` loopback tests for status,
  malformed/chunked responses, disconnects, and timeouts.
- `ps-probe`: URL from argv or `PICOSCREEN_MOONRAKER_URL`, loopback default,
  read-only requests only, sanitized output.
- ISA x Tier build matrix documented; no target claimed before it builds.

Exit criteria: formatting, Clippy with warnings denied, and workspace tests
pass in WSL for `eco`; tier-feature conflict checks fail as intended; dependency
inspection proves no Tokio/Reqwest/Rustls in `ps-moonraker`; no test contacts a
printer.

### M2 - Stripped Slint, universal display/input, and layout engine

- Lock Slint with `default-features = false`, `renderer-software`, and a custom
  `MinimalSoftwareWindow` platform. RGB565 render path; build-time embedded
  fonts/icons; zero FreeType/X11/Wayland dependencies.
- Replace Xvfb snapshots with headless `MinimalSoftwareWindow` RGB565 snapshots
  produced directly from Rust; compare deterministic images at all six
  breakpoints.
- Implement framebuffer pixel formats, touch discovery plus 5-point
  calibration, backlight discovery, and host simulation in `ps-hal`.
- Implement Material 3 Expressive/HCT themes, tiered spring motion, Home and
  screen shells, Desktop Simulator toolbar, `layout.toml`, `hw_guard`, and
  `picoscreen.cfg` import against the reference HTML.

Exit criteria: snapshot matrix inspected at every breakpoint; no FreeType/X11/
Wayland in the dependency tree; config/guard and pixel-conversion tests pass;
no device claim without an on-device render.

### M3 - Live session, lightweight WebSocket, and introspection

- One dedicated session thread owns blocking HTTP and WebSocket I/O,
  subscriptions, partial-update merging, eventtime handling, bounded channels,
  capped reconnect/backoff, re-subscribe, and clean shutdown.
- Add `/printer/objects/list` and `configfile` introspection for
  Klipper/Kalico capabilities. Live mode remains read-only.
- Console/Tune/Calibrate read-only views consume snapshots; absent objects hide
  controls. Optional TLS is compiled only for `pro`/`full` remote profiles.

Exit criteria: loopback tests cover fragmented frames, malformed input,
  disconnect/reconnect, backpressure, and shutdown; dependency inspection proves
  TLS is absent from the three local-only tiers; live printer probing is manual
  and read-only.

### M4 - Typed controls, authorization, and calibration parity

- Typed intents for Console/Tune, home/move/extrude, heaters, fans/lights,
  print start/pause/resume/cancel, emergency stop, probe/sheets, PID, and MPC.
- Capability and `hw_guard` gating, operating bounds, single-use generation
  binding, 2 s freshness, mandatory confirmation, and no retry after an
  uncertain submission.
- Complete bed-mesh 2D/3D, Input Shaper, Probe/Sheets, PID, and Kalico MPC
  views with tier-appropriate rendering and no invented controls.

Exit criteria: mock-only tests cover encoding, authorization, stale/read-only
  rejection, uncertain outcomes, and unsupported capabilities. No live command
  execution without explicit approval.

### M5 - Files, spools, modules, and remaining template parity

- Capability-gated file browser, queue/history, remaining System groups, and
  optional camera modules with bounded caches and lazy media work.
- Spools, multi-tool, AFC/MMU, and Spoolman support from runtime inventory;
  unselected modules contribute no tasks, buffers, assets, or dependencies.
- Treat filenames, G-code, metadata, and camera responses as untrusted.

Exit criteria: fixture tests cover absent capabilities and malformed metadata;
  module-exclusion dependency/binary checks pass; reference-template parity is
  reviewed at every breakpoint.

### M6 - Tier hardening, measured performance, and full-tier tools

- Enforce tier feature/dependency budgets and implement `full`-only Git updater
  plus `Dev`/`cfg` panel. Updates require confirmation and never run during a
  print; packaging/rollback is completed in M7.
- Measure host first, then real devices, using the same commit, scenario, and
  sampling method. Record median and peak RSS plus average/peak CPU during a
  10-minute Home idle and a 5-minute scripted interaction run.

Acceptance roofs (device measurements, not host estimates):

- `ultra-eco`: RSS <= 5 MiB in both scenarios.
- `eco`: RSS <= 8 MiB in both scenarios.
- `balanced`: RSS and CPU strictly below **both** HelixScreen and GrumpyScreen
  measured on the same device, OS, display, scenario, and sampling window.
- If a competitor or device cannot be measured, the corresponding acceptance
  remains unverified; no estimated comparison may be presented as a pass.

### M7 - Reproducible ISA x Tier releases

- Reproducible artifacts for validated `armv7`/`aarch64`/`mipsel` targets and
  all supported tiers from one commit, with version/tier/ISA/commit/checksum
  metadata.
- Installer, config-preserving upgrade, verified update, known-good rollback,
  and isolated-root failure tests. Prefer CI artifacts; never compile on a
  low-memory printer host.
- Never update during a print. Publishing, transferring, and deploying require
  explicit approval.

### M8 - Hardware and competitor qualification (gated)

- Qualify framebuffer formats, touch/calibration/rotation, backlight, thermal
  behavior, startup, and long-run stability on each claimed display class.
- Repeat the M6 resource protocol on physical devices, including the
  HelixScreen/GrumpyScreen comparison for `balanced`; record raw evidence.
- Deploy only through `/deploy-printer`, step by step, with backup, checksum,
  health check, and tested rollback. M1-M7 host evidence never substitutes for
  this qualification.

## Verification commands

Run in WSL (see `.opencode/rules/wsl-build.md`):

```
cargo fmt --all -- --check
cargo clippy --workspace --all-targets --message-format=short -- -D warnings
cargo test --workspace --quiet
```

`/check` runs the same gates with trimmed output. Tier/dependency matrix checks
are added at M1 and extended in M2/M3. A milestone closes only when its exit
criteria and these gates pass at the same commit.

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

## Open decisions

- Lightweight TLS implementation for `pro`/`full` is selected at M3 by measured
  size/RSS; it must not leak into local-only tiers.
- `mipsel` toolchain and target support remain unclaimed until cross-build and
  device evidence exist.
- 3D mesh/Input Shaper rendering budgets are finalized at M4 from measurements,
  with 2D/table fallback preserved.
- Authentication storage is decided at M3; secrets never enter the repository,
  snapshots, fixtures, or logs.
