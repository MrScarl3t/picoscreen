# PicoScreen Architecture

Status: production modules split into bounded components, with shared atomic
configuration writes, parsers, and network helpers. Reproducible static musl
release bundles include checksum verification and upgrade/rollback support.

## Module graph

```
picoscreen.cfg/layout.toml -> app -> session -> Moonraker socket
                                  |             |
                                  v             v
                                model ------> ui/screens -> widgets/m3_factory -> platform
                                                            |
                                                            v
                                                     SDL2 simulator
src/probe -------------------------------> net
```

`third_party/m3_factory/` is vendored Material 3 Expressive 1.5.0 (LVGL 9.6
only, locked by `third_party/m3_factory.sha256`, upstream PR workflow). First-party
widgets live in `src/ui/widgets/`, with palette math in
`src/core/ps_ui_palette.{c,h}` and the RGB565 PNG writer in
`src/ui/ps_ui_png.{c,h}`. The retired `libs/m3e/` tree no longer exists.

The configuration and layout files feed the single-owner app loop. The session
turns the Moonraker socket into an immutable model, and screens render that
model through shared `m3_factory` primitives and first-party widgets; the SDL2 simulator uses the same UI
path. See the [milestone history](STATUS.md) and the existing [offline
verification notes](ARCHITECTURE.md#testing).

Moonraker-managed Stable ZIP updates replace the dedicated install prefix.
Moonraker preserves `etc` and `var` and uses `release_info.json` to select the
fixed ISA/tier ZIP. The native installer checks the same build identity and
refuses to write into a registered tree. See [INSTALL.md](INSTALL.md).

## M1 implemented surface

- `src/core`: fixed `ps_printer_id`, `ps_print_state`, `ps_heater_state`,
  `ps_capabilities`, `ps_server_info`, and `ps_snapshot`; typed `ps_err_t`;
  `PS_SNAPSHOT_FRESH_MS = 2000`; tier budgets; monotonic clock. No I/O or heap.
- `src/config`: X-macro settings and module registries in `settings.def`;
  bounded `picoscreen.cfg` parser/writer covering legacy sections and aliases
  (`mode`, `performance_profile`, `retry_delay_s`, `shortcuts`), plus
  `[modules]` booleans. All writes are bounded; no secrets are logged.
- `src/net`: raw non-blocking POSIX HTTP/1.1 GET with `poll()`, connect/write/
  read/total deadlines, 32 KiB body and 8 KiB header limits, content-length and
  chunked decoding. Vendored yyjson 0.12.0 parses inside a 64 KiB fixed arena.
  Read-only `/server/info`, `/printer/info`, `/printer/objects/list`, and
  `/printer/objects/query` cover discovery. `ps_ws` implements RFC 6455 client
  framing (masked writes, fragmentation reassembly, ping/pong/close, 64 KiB
  bound) with an incremental non-blocking connect/Upgrade handshake and a
  bounded TX queue, so `step()` never waits on the network. `ps_session` owns
  the DISCONNECTED/CONNECTING/DISCOVERING/SUBSCRIBING/LIVE/BACKOFF state machine
  with capped 500 ms-10 s backoff, re-discovery, re-subscribe, keepalive, and
  2 s staleness detection. Calibration data belongs to each session instance;
  partial bed-mesh and exclude-object notifications preserve omitted fields.
  `ps_cmd` encodes validated intents into
  `printer.gcode.script`, `printer.print.*`, `printer.emergency_stop`,
  `server.job_queue.post_job`, `machine.reboot|shutdown`,
  `machine.update.client`, and `machine.device_power.device` JSON-RPC params
  with strict JSON escaping. Print start can prepend `G28`,
  `BED_MESH_CALIBRATE`, and `PURGE_LINE`; spool load/unload uses
  `SET_ACTIVE_SPOOL` plus `LOAD_FILAMENT`/`UNLOAD_FILAMENT`, gated on detected
  `gcode_macro` capabilities. The session accepts at most one
  in-flight mutating request (bounded two-entry queue), and a disconnect or
  timeout before the ACK surfaces `PS_ERR_UNCERTAIN` without resending.
- `src/probe`: sanitized read-only CLI. URL comes from argv or
  `PICOSCREEN_MOONRAKER_URL`; `PICOSCREEN_MOONRAKER_TOKEN` is optional and never
  printed.
- `cmake/toolchains/`: static musl `zig cc` targets for x86_64, armv7,
  aarch64, and mipsel. Production release uses LTO, strip, and zero
  `DT_NEEDED`.

## Ownership and data flow

- `src/app` owns the single-threaded `poll()` loop, LVGL tick, and the Moonraker
  session. Descriptors and queues are bounded. `ps_app` multiplexes the touch
  fd, Moonraker WebSocket fd, and a shutdown self-pipe with a timeout clamped to
  100 ms and otherwise derived from `lv_timer_handler()`. Signals only latch a
  stop and write the pipe.
- `src/net` publishes immutable `PrinterSnapshot` values into a fixed-capacity
  queue. It never touches UI objects. There is no inbound HTTP listener; the
  retired port-8088 remote UI is gone and the client is strictly outbound.
  `ps_session` keeps a 24-line console ring fed by live `notify_gcode_response`
  events plus a one-shot `/server/gcode_store?count=40` seed, and resolves the
  kinematics name from `/server/files/config/klipper-readonly/machine.cfg`.
- Network request formatting uses `ps_url` for shared host headers and
  `ps_net_socket` for nonblocking socket initiation. HTTP request construction,
  WebSocket lifecycle, and subscription setup live in separate modules;
  `ps_json_access.h` and `ps_sensor_parse.h` share parsing primitives.
- Moonraker merges live `extruder.pressure_advance`, `toolhead.max_accel`/
  `max_velocity`, and `bed_mesh.probed_matrix`/`profile_name` (bounded 9x9,
  validated) in both WebSocket and legacy query paths.
- `src/ui` renders the latest snapshot via `lv_subject`/`lv_observer` and emits
  typed `Intent` values. It never performs I/O. The UI facade owns the model
  copy and lifecycle, `ps_ui_nav` owns navigation and scroll state,
  `ps_ui_state` exposes model and screen eligibility, `ps_ui_style` applies
  display styles, `ps_ui_settings` dispatches setting mutations, and
  `ps_ui_history` owns the temperature history ring. Screens live in
  `src/ui/screens/` and compose
  only `m3_factory` templates through `ps_ui_m3` plus `src/ui/widgets/`. The shell uses a 74 px rail (44 px icon-only when
  both dimensions are <= 480x320) with Material Symbols glyphs, labels only
  when `min(w,h) > 360 px`, and a red octagon-style E-STOP at the rail foot.
  A tonal pill marks the selected icon within the rail.
- Home is composed from `ps_home`, `ps_home_tiles`, `ps_home_graph`, and
  `ps_home_library`; the temperature graph reads `ps_ui_temp_history()` each
  second, skips unset leading samples, and selects exact reference series colours.
  Print splits into
  `ps_print_files`, `ps_print_active`, and queue/history views. The Print
  Statistics modal observes published job metrics while it is open and
  summarizes the bounded recent history supplied when it opens. Console adds
  `ps_console_tune` (live PA/accel/velocity steppers + Kalico MPC feedforward),
  `ps_console_autocomplete` (reserved suggestion row), `ps_console_calibrate`,
  `ps_console_mesh` (live Bed Mesh pane), and `ps_console_keyboard`; System
  opens `ps_system_pages` sections (Printers, Network, Display & Theme, Updates,
  Safety & UI, AFC/MMU, Host Health, About) plus nested Recovery, Maintenance,
  Backup, and Guide pages (`ps_system_recovery`, `ps_system_utility`). Network
  actions use the asynchronous Wi-Fi worker and render scan results in a modal.
  The Updates UI stays busy while its refresh command and status request are
  pending. The poll loop publishes the updated model when the request ends. Shared
  canonical 100-entry UI event ring lives in `ps_ui_events` and is observed by
  `ps_ui`; settings notify a single observer and app actions dispatch through
  `ps_ui_request_action`. Modal actions live in
  `ps_modals_actions`/`ps_modals_motion`/`ps_modals_preheat`/
  `ps_modals_light_fans`; the temperature dialog splits into `ps_modal_temp`
  (state, paint, callbacks) and `ps_modal_temp_ui` (layout). Spools adds
  `ps_spools_editor` (draft and actions), `ps_spools_editor_layout` (modal sizing),
  and `ps_spools_editor_materials` (material choices); shared segment/flat-box helpers live in
  `src/ui/ps_ui_segments.c`.
- Home selects the light or motion tile from the discovered controllable light
  capability. Direct single-tool Spools presents one T0 slot while inventory
  retains every spool. With lane data, Toolheads marks a loaded lane active
  when its assigned spool ID matches the active spool ID. AFC/MMU lane and
  path controls require a detected changer.
  The terminal log uses remaining flex space while the keyboard is open or closed.
- Print queue and history request thumbnail metadata only while their view is
  active and reuse the bounded file thumbnail cache. The camera dialog opens
  asynchronous camera discovery, decodes one bounded preview, and releases
  request and image storage when closed.
- UI intents cover heaters, preheat/cooldown, fans, light, motion, extrusion,
  print start (with mesh/level/purge), queue add, pause/resume/cancel, speed,
  flow, Z-offset, exclude object, calibrations (mesh, shaper, probe, PID, MPC),
  firmware restart, host reboot/shutdown, device power, updates, spool
  load/unload, raw gcode, and E-STOP. Screen lock is local UI state and is never
  transmitted.
  A command buffered by the WebSocket transport is tracked by request ID
  while the socket drains, so backpressure cannot enqueue it twice.
- `src/layout` owns `layout.toml` (tile order/visibility/rotation), the bounded
  `hw_guard` AST parser/evaluator, and breakpoint resolution. Invalid guards and
  unknown widget ids fail closed.
- LVGL uses a 256 KiB builtin heap (`third_party/lvgl/lv_conf.h`), sized for the
  eco Home grid plus modal overlays; the simulator renders into one RGB565 full
  framebuffer allocated outside the LVGL heap. String and formatting functions
  use libc. Fully blanked displays pause UI timers. Visible ambient and fault
  overlays keep their timers. Process diagnostics run only on Dev or Host Health.
  Host Health also launches a bounded-stack background worker for CPU, RAM,
  storage and uptime every three seconds while visible. The app copies completed
  samples without waiting, and unavailable measurements show placeholder values.
- `sim/` provides the SDL2 interactive preview and the headless
  `--snapshot <view> <WxH> <dark|light> <out.png>` RGB565 CLI; both use the same
  UI and deterministic mock model. Interactive mode accepts
  `--url http://host:port` for a read-only live session and otherwise uses the
  offline mock by default; transmitting commands additionally requires
  `--allow-control`, never used in tests or against the printer.
- `src/core` validates intents against capabilities, operating bounds, tier
  policy, and 2 s snapshot freshness. `PS_ERR_UNCERTAIN` is reported instead of
  retrying, and `ESTOP` bypasses only the freshness/print-state gates.
- `src/platform` auto-discovers `/dev/fb*`, `/dev/input/event*`, and
  `/sys/class/backlight/*` with CLI/config overrides. `ps_fbdev` maps the
  framebuffer, converts LVGL's partial RGB565 buffer to RGB565 or XRGB8888, and
  supports 0/90/180/270 software rotation. `ps_evdev` handles single-touch and
  MT Type A/B, scales raw axes, and transforms coordinates into rotated logical
  space. `ps_backlight` scales sysfs brightness and implements idle dim/off with
  wake-tap swallowing. Missing hardware degrades cleanly (display-only or
  no-dimming), never fails the boot.
- `picoscreen` loads `picoscreen.cfg` and `layout.toml` (defaults on failure),
  wires the session, intent sink, and UI, and exposes `--config`, `--layout`,
  `--url`, `--fb`, `--touch`, `--rotation`, `--read-only`, and
  `--headless-bench <s> [--size WxH]`. Bench mode runs the same loop against an
  in-memory framebuffer and offline mock data. UI refresh intervals are 16 ms
  on Balanced, Pro and Full, and 33 ms on Eco and Ultra-Eco. SDL2 and Web
  previews use direct RGB565 rendering into their existing full-size buffers.
  M3E gradients use two stops. Screen source checks enforce shared card,
  action, and filter primitives and the LVGL 9.6 flag setters. The bounded ARGB8888 spool raster lives outside
  the LVGL object heap and is released on object deletion. The active halo
  rotates the cached raster, so the renderer does not regenerate the SDF on
  each frame. Only active spool cards request halo animation. Print progress
  tracks the existing progress subject and the floating actions live in the
  print card body. The overlay facade pauses decorative progress and spool
  animation for dark sleep, AOD, screen lock, and printer faults. The shell
  owns one warning timer per connection outage. It cancels the waiting
  Snackbar on reconnection or firmware shutdown, which takes priority.
- The self-update check polls the hash and manifest child through the main
  event loop. Missing or invalid `BUILD-INFO` leaves the build unverified and
  requires explicit consent to install. If an expected digest is available,
  failure to verify it stops the check before the manifest download. The
  launcher sources the checked helper descriptor with its installed path as
  `$0`, which keeps existing updater scripts compatible. Release packaging
  compiles the advertised release version into the executable and generates the
  helper's policy lock names from `src/config/settings.def`.
- An unreadable or malformed OEM policy locks edits and privileged UI actions.
  An absent default policy leaves the standard controls available. Applying a
  profile respects the same locks as editing each setting directly.
- The file fetcher uses one non-blocking `ps_http_async` request at a time.
  The gcode file list is refreshed while the session is LIVE, then thumbnails
  are fetched into the bounded `ps_thumb_cache` under unique download keys.
  File details are retained across refreshes only while path, size, and
  modification time match. Fetches run only while the WebSocket session is
  live and are disabled in bench mode. Switching printers aborts and resets
  background clients before they use the selected printer's URL. The switch
  clears temperature history and preserves the local USB mount. Pinned
  thumbnail pixels remain valid until their widgets are deleted. The single UI
  owner lazily allocates one process-lifetime PNG workspace. Pinned writes
  return `PS_ERR_BUSY` before decoding. Linux mount notifications trigger USB
  rescans, with timed polling when the watch is unavailable.
- `src/probe` is a read-only diagnostic binary for `/server/info` and object
  queries.

The USB Refresh action schedules an immediate mount poll and file-list request
on the runtime poll loop. The UI model carries the request's busy state so the
toolbar can disable repeated taps. Queue clearing uses a confirmed intent and
Moonraker's job queue endpoint.

## Startup HTTP buffers

Console history, kinematics and calibration run in sequence on one startup
job. Its owner selects the parser. Other fetchers retain independent sockets,
raw bytes and framing progress. Startup, files, USB, spools and updates borrow
one decoded response on the poll thread. Each consumer finishes parsing and
copies its results before the next job advances. HTTP parsers use a bounded
temporary JSON arena. USB sorting uses a temporary list and retains only the
visible rows. These choices reduce permanent storage at the cost of serial
startup latency and transient allocations.

### Historical measurements before startup serialization

The following measurements cover the earlier response-only change, when
the three startup jobs still ran concurrently.

On ARMv7, all five tiers previously reserved three 74,380-byte job/response
pairs. Each pair held a 41,528-byte job and a 32,852-byte response. Reuse
reduces `sizeof(ps_app)` by 65,136 to 65,296 bytes across the five tiers.
The instrumented x86-64 Balanced build's BSS fell
from 1,609,472 to 1,544,352 bytes.

Offline WSL2 tests used split headers and bodies, a chunked console response,
and a disconnect while all three requests were pending. All three jobs
overlapped and the next connection produced its own console, kinematics,
and calibration data. The table gives median milliseconds from LIVE to all
three results over six runs per build and case. This includes three
alternating baseline and reuse trials.

| Loopback case | Before ms | Reuse ms | Resident pages before / reuse |
| --- | ---: | ---: | ---: |
| Small responses, cold connect | 266.5 | 268 | 28 / 20 KiB |
| Small responses, reconnect | 263.5 | 269 | 28 / 20 KiB |
| About 24 KiB per response, cold connect | 277.5 | 276 | 172 / 116 KiB |
| About 24 KiB per response, reconnect | 264.5 | 265 | 172 / 116 KiB |

Timing shifts were smaller than host run-to-run variation. Resident pages
were measured with `mincore` over the startup buffer region, including
boundary pages. The figures describe that region. Printer RSS and startup
latency remain unmeasured.

### Overlapping startup config reads

Kinematics and calibration share a GET when both are ready to start the same
config path in the same poll turn. Each parser consumes the decoded response
before another job can overwrite it. Both readers advance independently on
error. The app drops shared ownership on disconnect or printer switch.

In offline Balanced loopback runs at 800x480, overlapping `machine.cfg`
requests fell from two to one on cold connect and after an interrupted
reconnect. Successful config body bytes fell from 49,122 to 24,561 on cold
connect and from 49,120 to 24,560 after reconnect. The missing-file fixture
also saved one request (six to five). It retained the independent
`printer.cfg` reads because calibration reaches that file after two other
fallback paths. Both configurations produced the expected kinematics and
calibration, including distinct results from the new connection.

## UI model fingerprint cost

The app hashes the whole UI model when sync detects a change or requests a
refresh. Snapshot sequence and timestamp are excluded so repeated status values
can skip a UI apply. A forced refresh still applies the model.

Measured at 800x480 with a Balanced Release build on a Ryzen 9 8945HS under
WSL2. Each row represents three eight-second runs of the actual poll loop with
local-only instrumentation. Each fingerprint scanned 44,480 bytes. CPU time is
the median thread CPU time spent hashing, after subtracting the measured timer
overhead per call.

| Offline workload | Hash calls | Bytes scanned | Duplicate skips | UI applies | Forced refreshes | Hash CPU ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Idle mock model | 3 | 133440 | 0 | 3 | 0 | 0.35 |
| 4 Hz status with repeated and changing temperatures | 36 | 1601280 | 29 | 7 | 0 | 2.39 |
| 30 Hz status with one reconnect | 214 | 9518720 | 190 | 24 | 0 | 12.37 |
| 4 Hz status, file updates, and scrolling | 42 | 1868160 | 29 | 13 | 8 | 2.67 |

The file workload enabled the normal file fetcher against a loopback mock and
performed 35 scroll movements per run. The 4 Hz status and stress workloads
spent about 0.03% and 0.15% of one host core on hashing. Measurements support
keeping the current whole-model fingerprint on the host. Printer CPU cost
remains unmeasured.

## M14.5 touch, theme, network, and printers

- Touch/loop performance: LVGL indev runs in event mode with `scroll_limit` 24
  and `scroll_throw` 8. `PS_APP_TOUCH_TICK_MS` is 16 for bounded active touch
  draining via `ps_app_touch_poll()`; `ps_evdev` queues multi-SYN pending
  samples. The app skips duplicate UI updates by model fingerprint, emits diag
  only when values change, and idles around ~1.4% CPU.
- Theme/light and scroll: `ps_ui_m3` provides fill-only shared token styles
  (`ps_ui_m3_apply_fill()`) backed by `ps_ui_palette` and the vendored
  `m3_context_t`; role-surface widgets bind token roles and fully
  refresh on theme/seed changes. `ps_ui` recursively captures and restores
  nested vertical scroll offsets on same-screen refresh. Display & Theme and
  Wizard Step4 include a 7th rainbow seed pill opening the shared compact HSL
  Custom Seed Color modal (hue/saturation/lightness sliders, live swatch/hex;
  Apply rethemes and persists via SAVE_CONFIG, Cancel discards).
- WiFi/network: `src/platform/ps_net_wifi*` is split into bounded fork/execve
  command helpers (`_cmd.c`, no shell, 1500 ms per command, 2400 ms scan
  budget), pure parsers (`_parse.c`, including `/proc/net/route` gateway
  fallback), and domain operations. `ps_wifi_status_read()` is a non-forking
  cached getter. A single worker handles status refresh, scan, connect, and
  disconnect. The UI polls completion and rebuilds the Network page on the UI
  thread. The app joins the worker during cleanup. Status refresh also detects
  wired interfaces with sysfs link state and IPv4 addresses from getifaddrs,
  and distinguishes native Ethernet from USB adapters. System -> Network shows real
  `wpa_cli`/`ip` status, bounded scan/connect/disconnect, DHCP/Static IP and DNS
  config via `ps_ui_cfg_*`, and explicit unavailable/tool notices. Shared
  `ps_text_keyboard` supplies the full alphanumeric/symbol touch keyboard for
  Network and Printers modals.
- Printers: `src/config/ps_printers*.c` splits store/parse/io for
  `printers.cfg` beside `picoscreen.cfg` (versioned atomic temp + fsync + rename,
  max 8 profiles, seeded from `moonraker_url`). System -> Printers supports
  add/edit/rename/delete with confirm and last-printer guard, Active badge, and
  Switch; switching shuts down, reconfigures, and starts the live session
  without restarting the binary and persists `moonraker_url` in config.
- Screen rules: modularity is cohesion-based (no fixed line cap; zero mutual
  C-file call pairs), and `src/ui/` has zero raw `lv_obj_set_style_*` calls or
  6-digit hex literals outside shrink-only legacy caps (currently empty).

## M18 network, platform, and calibration hardening

- Network: WebSocket client key/mask entropy uses secure `getrandom()` with
  `/dev/urandom` fallback; timeout-honoring `ps_ws` send propagates incomplete or
  timed-out writes; JSON-RPC accepts present `result: null` as success while a
  missing result is a protocol error; thumbnail path encoding preserves path
  segments; Bearer token CR/LF and oversize rejection covers files, spools, and
  updates fetchers; update state has a single derivation path.
- Platform: `ps_evdev` logs `EVIOCGABS` failures and fails open, closes the
  device on EOF/errors, resets state and pending samples on `SYN_DROPPED` until
  a fresh `SYN_REPORT`, emits `raw_x`/`raw_y` events, and validates spans in
  `ps_evdev_set_calibration`; `ps_fbdev` rejects memory-surface overflow.
- Calibration/config/UI: `[touch]` `min_x`/`max_x`/`min_y`/`max_y` persist in
  `picoscreen.cfg` and apply at startup or live cfg set; new `ps_calibration`
  provides a full-screen 5-point rotation-aware touch calibration overlay on
  `ps_ui_layer()` opened from Display & Theme, fitting raw bounds by
  least-squares and saving via `touch.*` + `PS_UI_ACTION_SAVE_CONFIG`.
- Cleanup/tests: retired `libs/m3e` palette/PNG helpers moved to first-party
  `src/core/ps_ui_palette.{c,h}` and `src/ui/ps_ui_png.{c,h}`; new offline tests
  `http_async`, `spools_net`, and `updates_net` added. Cohesion-based
  modularity replaced the 300-line cap, with zero raw `lv_obj_set_style_*`
  and zero 6-digit hex literals in `src/ui/`.

## M19 optional capabilities, camera/dryer UI, USB, and TLS

- Capabilities: `PS_CAP_DRYER` is bit 26. `ps_moonraker_parse` maps
  webcam/camera object names to `PS_CAP_CAMERA` and dryer/filament_dryer names
  to `PS_CAP_DRYER`; chamber detection accepts any object name containing
  `chamber` (including heater and temperature-sensor chamber objects). AFC/MMU
  multi-tool handling and `SELECT_TOOL` validation accept either
  `PS_CAP_MMU` or `PS_CAP_AFC`. Mock data and fixtures cover AFC, chamber,
  camera, and dryer. The reference printer lacks chamber, camera, USB, dryer,
  and AFC, so every related UI surface stays capability-gated and degrades to
  an honest unavailable state.
- Camera: `ps_modal_camera.c/.h` exposes the Home Camera action when the
  module is enabled and Moonraker is connected, including database-only
  setups. Discovery tries enabled Moonraker cameras first, then Moonraker web
  UI database configs if none yield a preview. The modal opens on the first
  reachable camera and can cycle through the discovered sources. Absolute HTTP
  camera URLs retain their advertised authority and path. Relative routes
  retry through the port-80 proxy if the Moonraker origin fails. Each camera
  tries a snapshot first, then one complete JPEG from a raw or multipart stream.
  Media reads have a 128 KiB body limit and a three-second HTTP timeout. JPEG
  previews use TJpgDec with a 1280-pixel dimension limit. PNG previews reuse
  the bounded thumbnail decoder on Eco and higher tiers.
  The modal also offers local Zoom 1x/2x/4x/8x, Rotate/Flip/Mirror toggles,
  Refresh, Timelapse On/Off, capture-frame counting/reset, and Close. A failed
  discovery shows a short camera status.
- Filament dryer: `ps_modal_dryer.c/.h` provides gated PLA, PETG/TPU, ABS/ASA,
  and PA/PC presets and persistent UI drying state. Start emits bounded
  `DRYER_START TEMP=<C> DURATION=<minutes>` gcode; Stop emits `DRYER_STOP`.
  `ps_spools_dryer.c/.h` adds the Spools toolbar `Dryer`/`Drying <temp>C`
  action only when `PS_CAP_DRYER` is present.
- USB hot-plug: `src/platform/ps_usb_mount.c/.h` parses bounded
  `/proc/self/mounts` and supports the `PICOSCREEN_USB_MOUNT` test/override
  watcher. `src/app/ps_app_usb.c/.h` performs bounded asynchronous
  `/server/files/list?root=usb` refreshes into model
  `usb_present`/`usb_mount`/`usb_files[16]`. Insertion makes the first request
  eligible immediately. A failure waits 5 seconds before retry, and a successful
  listing refreshes after 10 seconds. `ps_print_usb.c/.h` renders the
  third Print `USB` tab only while a drive is present and falls back to Files
  when it disappears. On insertion, `ps_usb_banner.c/.h` shows a banner in
  the shell content slot for 5 seconds. Shell rebuilds preserve the countdown,
  and external deletion cancels it. Tapping the banner opens Print -> USB.
- TLS/HTTPS: CMake `PS_ENABLE_TLS` detects mbedTLS and sets
  `PS_HAVE_MBEDTLS` to 0/1. `src/net/ps_tls.c/.h` provides SNI, certificate
  verification, and a bounded non-blocking handshake/read/write when built;
  otherwise it returns `PS_ERR_UNSUPPORTED`. `ps_url` parses `https://` only
  for TLS-capable tiers (`pro`/`full`; `eco`/`balanced` reject it), and HTTP
  sync/async transports wire TLS without requiring mbedTLS for cross/release
  builds. The WebSocket transport remains plaintext-only and explicitly rejects
  TLS/WSS URLs in `ps_ws_connect`/`ps_ws_open_start` and
  `ps_session_configure`; it never silently downgrades.

## Build and tiers

CMake + Ninja; production artifacts use `zig cc`, static musl, LTO, stripping,
and zero `DT_NEEDED`. `ultra-eco`/`eco` use `-Oz`; `balanced`/`pro`/`full` use
`-Os`. `eco` is the default and first target. Exactly one tier feature is
allowed; no printer-specific builds or `#ifdef` branches. Host tests are built
only for native targets. CMake accepts `-DPS_BUILD_COMMIT=<sha>` for source
archives. Git checkout builds default to the current commit.

## Configuration

- `layout.toml`: screens/widgets, order/visibility/size, and safe `hw_guard`
  AST expressions. Invalid guards fail closed. M2.
- `picoscreen.cfg`: compatibility/import path. Secrets never enter snapshots,
  fixtures, or logs. Parser is bounded to 64 KiB and 255-byte lines; M11 added
  atomic debounced saves, and M12 extends the schema with theme font/motion
  speed, UI safety/estop/fault/log/language, ambient sleep controls, connection
  auto-reconnect/retry, and maintenance hour counters. Export/import/reset use
  `.export`/`.pre-reset` sibling files with confirmations. Import allocates its
  bounded file buffer only for the read and parse.
- UI language strings are generated from the five JSON catalogs at build time.
  The selected language index resolves immutable strings without runtime JSON
  parsing or translation heap allocations. See [I18N.md](I18N.md).
- `printers.cfg`: versioned printer profile store beside `picoscreen.cfg`, max
  8 profiles seeded from `moonraker_url`, written atomically via temp + fsync +
  rename; switching profiles persists `moonraker_url`.
- Configuration, device configuration, printer profiles and layout saves use
  `core/ps_file_atomic`: exclusive close-on-exec temporary files, bounded
  permissions (0644 or tighter existing mode), file fsync, rename and parent
  directory fsync. Parsers consume explicit caller-owned state, with common
  bounded string helpers in `core/ps_str`.
- X-macro registries (`widgets.def`, `screens.def`, `settings.def`) are the
  single source of truth for list-driven UI and settings. M1 ships
  `settings.def`; the UI registries land with their modules.

## Release packaging

The browser demo builds the same LVGL UI with Emscripten and uses simulator
state. The browser build omits the Linux framebuffer, input, and Wi-Fi
backends. The Pages 3DBenchy viewer plays sliced outer-wall geometry.

- `scripts/package-releases.sh` builds all validated ISAs (`armv7`, `aarch64`,
  `mipsel`, `x86_64`) x tiers from one commit with `zig cc`, Release LTO, stripping, and
  zero `DT_NEEDED`. Output stays under
  `$HOME/.cache/picoscreen-releases/<version>/`, never in Git.
- Each bundle is `picoscreen-<version>-<isa>-<tier>.tar.gz` with the binary,
  POSIX `install.sh`, `config/picoscreen.cfg.example`, `config/layout.toml`,
  `docs/BENCHMARKS.md`, and `BUILD-INFO` (version/tier/ISA/target/commit/epoch/
  linkage/binary SHA-256). Archives are reproducible (`--sort=name`, fixed
  `--mtime`, `gzip -n`); `SHA256SUMS` covers every archive.
  `full-custom` packages the full-tier binary with OEM device and policy
  examples. See [Release operations](RELEASING.md).
- `packaging/install.sh` is strict POSIX sh (dash/BusyBox ash). It verifies the
  bundled binary, config, and layout SHA-256 from `BUILD-INFO`, refuses to write
  without `--yes`, and publishes staged files with same-filesystem renames.
  The install lock covers executable and `BUILD-INFO` activation and backup
  publication. If a move fails, the installer restores files already replaced
  from local snapshots. Manual rollback stages copies of the saved binary,
  identity, and config so a failed move leaves those backups available for
  retry. The binary backup's `.sha256` sidecar is verified before rollback.
  Existing config is preserved on upgrade. The installer never executes the
  binary or config.
- `tests/test_release_pkg.sh` (CTest `release_pkg`) builds the four ISA
  bundles for one tier offline, checks static/stripped/machine headers, proves
  SHA256SUMS tamper detection and archive reproducibility, and exercises
  upgrade/rollback/refusal paths in a temporary prefix.

## Testing

- The offline UI suite renders `queue-history` and `move-home` at six sizes.
  It scrolls each status card into view and checks the motion controls before
  scrolling. At 532×300 it also sends a 90 ms pointer press to Print from Home.
  This exercises LVGL after wake filtering, without a printer or evdev device.

- Offline fixtures and POSIX loopback servers only; no live printer in tests.
- `m3_factory` v1.5.0 is vendored read-only with an upstream PR workflow;
  first-party widgets render through the shared UI snapshot harness.
- CTest gates: core validation/freshness, cfg round-trip and legacy aliases,
  intent encoding and authorization (read-only, stale, generation replay,
  capabilities, bounds, cold extrusion, unhomed jog, filenames, confirmation),
  and loopback success/timeout/malformed/oversized/chunked/disconnect cases.
- Warnings are errors in every tier build.
- Offline CI checks formatting across `src`, `tests`, and `sim`.
  `scripts/check-source-policy.py` enforces cohesion-based modularity (0 mutual
  C-file call pairs), header contracts, locked m3_factory SHA-256, public-text
  endpoint hygiene, and the banned function list.
- The host suite has 41 functional CTest entries plus the optional release
  packaging test when cross-build tools are installed. UI tests use
  `ps_ui_test_harness` and domain modules, while core tests cover bounded
  strings and durable atomic file replacement.
- M19 adds fixtures `objects_list_m19.json` and
  `objects_query_chamber.json`. Coverage includes AFC-only/MMU-only
  `SELECT_TOOL`, chamber parse/merge/validation, camera/dryer capability
  detection, TLS gating and explicit HTTPS/WSS rejection, USB mount
  parser/watcher plus async list/model sync, and UI snapshots
  `m19-camera`, `m19-dryer`, `m19-dryer-spools`, `m19-usb`, `m19-usb-empty`,
  `m19-chamber`, and `m19-chamber-modal`.
- Wi-Fi command/parser and printer profile store tests run offline alongside
  configuration tests.
- `scripts/check-ui-refs.py` checks the palette, nav, E-STOP, modal geometry,
  and edge bounds in rendered PPM captures (`PS_UI_RENDER_DIR`) and checks the
  screen source rules. Pass `--html PATH` for the additional prototype checks.

## Documentation map

- `docs/PLAN.md`: milestones and acceptance criteria.
- `docs/M3E_CATALOG.md`: locked `m3_factory` and first-party widget catalog.
- `docs/WIDGET_GUIDE.md`: adding screens/widgets/settings.
- The historical HTML prototype and screenshots are in
  `.local/archive/packet-07/reference/` on the archive owner's checkout and
  in `docs/reference/` at Git commit `05f1d3b`.

## Display metrics

Auto uses physical dimensions from fbdev when available and falls back to the resolution estimate. An explicit screen size takes precedence. Layout breakpoints use the available width and height in density-independent units after rotation. The app derives density from logical display resolution and physical diagonal. M3E applies that density to type and control metrics. The shorter viewport edge caps the scale at 124% per 480 pixels, with a 78% floor. This keeps fixed-size controls proportional on short panels while preserving the physical density calculation. On wider landscape Home layouts the quick-action and library columns take 25% and 33% of their respective rows.
