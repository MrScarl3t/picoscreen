# PicoScreen — Master Task List (M9 → M20)

**Repo:** `picoscreen` · **Branch:** `feat/ui-m3-expressive` (base commit `bbc5391`)  
**Reference:** `docs/reference/html/PicoScreen_V1_Pre20_simple_temp-v2.html`  
**Target Device:** `192.168.178.145` (Elegoo Centauri Carbon 2 · Allwinner `sun8i-t113s` · `532×300` 32bpp `fb0` · `event0` Sitronix · `platform/backlight` · Cosmos 26.11.0 / Kalico / Moonraker `:80` · BusyBox init)  
**Guardrails:** Pure C11 + LVGL 9.6.0 + static `musl` (`0 DT_NEEDED`) · `≤300` lines per `.c` file in `src/ui/screens/` · zero raw `lv_obj_set_style_*` or hardcoded hex colors in `src/ui/screens/` · OpenCode models: `deepseek-v4.1-flash` + `subq-savant-1.4-free` only.

**Legend:**
- **Priority:** `P0` Blocker/Broken on hardware · `P1` Core HTML parity · `P2` Polish/Hardening · `P3` Optional/Hardware-gated
- **Testability on `.145`:** `LIVE` = directly verifiable on Centauri Carbon 2 · `HOST` = unit/simulator only (hardware absent on `.145`)

---

## Completed Baseline (M0–M8b)
- [x] **M0–M7:** Toolchain, core types, INI parser, non-blocking WS, 37 typed intents + safety gates, Files/Queue/History + LRU RGB565 thumbnail cache, Linux `fbdev`/`evdev`/`backlight` runtime, 5-tier budgets, 15 reproducible static `musl` bundles + BusyBox `install.sh` rollback.
- [x] **M8a–M8b:** `.145` qualification (Kalico/Cosmos detection, `PS_MAX_OBJECTS=192`, `FBIOBLANK` unblank fix, `dim_level: 40`, `scripts/switch-printer-ui.{sh,ps1,bat}`, `2.5 MiB` RSS vs `grumpyscreen` `6.8 MiB`).
- [x] **UI Alignment Passes 1–3:** M3 dark palette (`#0F1218` / `#151922` / `#1B202B` / `#1E3A8A` / `#DC2626`), flat sidebar (`Home→Spools→Print→Console→System`), `:8088` remote UI removed.

---

## M9 — Critical On-Device Bugfixes (`P0` · `LIVE`)
Fix every active visual, crash, and logic bug discovered in the read-only audit and hardware photos.

- [x] **M9.1 — Fix Collapsed System Subpages (`image_bf6dc8.png`)**
  - **Files:** `src/ui/screens/ps_system.c`, `ps_system_display.c`, `ps_system_pages.c`, `ps_system_pages_info.c`
  - **Issue:** Opening `Display & Theme` (and other subpages) squashes the body container into two thin horizontal lines with zero visible controls.
  - **Fix:** Give the subpage scroll container explicit `flex_grow(1)`, `width(100%)`, `min_height(0)`, and proper child `LV_SIZE_CONTENT` heights so every subpage renders full-height and scrolls cleanly at `532×300`.
- [x] **M9.2 — Feed Real `MCU` & `Host` Samples into Home Temperature Graph**
  - **Files:** `src/ui/screens/ps_home_graph.c`, `src/ui/ps_ui.c`
  - **Issue:** `MCU` and `Host` series pass `sample == NULL`, so their lines never draw even though `MCU 33°C` is live.
  - **Fix:** Store `mcu_c` and `host_c` in the 128-sample temperature ring buffer and plot all discovered series; also fix the one-frame auto-range Y-axis label lag on `T0`.
- [x] **M9.3 — Fix Spool Editor `Swap` Bug & Core Spool State**
  - **Files:** `src/ui/screens/ps_spools_editor.c`, `src/core/ps_spools.c`
  - **Issue:** `Swap` submits `active_id` instead of the user-picked `s_pick_id`; `ps_spools_set_active()` leaves stale `active_id` on failure.
  - **Fix:** Submit `s_pick_id` and keep `active_id` atomic on error.
- [x] **M9.4 — Fix Preheat Preset Table Mismatch**
  - **Files:** `src/ui/screens/ps_modals_preheat.c`
  - **Issue:** Local display table `{205/60, 240/80, 260/100, 230/50}` can disagree with `ps_intent_preset()`.
  - **Fix:** Drive both UI labels and intent payloads from a single shared preset table.
- [x] **M9.5 — Guard Fans Modal Name Array Against OOB**
  - **Files:** `src/ui/screens/ps_modals_light_fans.c`
  - **Issue:** Positional array `{"Part cooling", "Aux fan", "Chamber fan"}` risks out-of-bounds read if `PS_UI_FANS_MAX > 3`.
  - **Fix:** Bounds-check index and fall back to `"Fan N"`.
- [x] **M9.6 — Core & App Hygiene Fixes**
  - **Files:** `src/app/ps_app_sync.c`, `src/app/ps_app.c`, `src/core/ps_files.c`, `src/layout/ps_layout.c`, `src/core/ps_budget.c`
  - **Fix:** Add missing `<stdio.h>` in `ps_app_sync.c`; stop wake-pipe close from clobbering `files.job.fd`; reset flags on queue/history clear; add tile bound check in `ps_layout_default()`; add NULL check in `ps_tier_has_tls()`; escape quotes in `ps_layout_write.c` and reject duplicate tile IDs.

---

## M10 — Display Performance, Adaptive FPS & True 0-FPS Dark Sleep (`P0` · `LIVE`)
Eliminate unnecessary CPU wakeups, make touch feel instant, and drop display CPU to 0% when dark.

- [x] **M10.1 — Adaptive Display Refresh Engine**
  - **Files:** `src/app/ps_app_loop.c`, `src/app/ps_app_display.c`
  - **Behavior:**
    - **Active (touch pressed or `< 1.5 s` since last touch/animation):** `16–33 ms` tick (`30–60 FPS`) for snappy scroll, dial drag, and transitions.
    - **Idle Awake:** `500 ms` tick (`2 FPS`), flushing only when LVGL marks dirty or `changed_only` telemetry changes.
    - **Dark / Blanked (`PS_POWER_OFF`):** **0 FPS** — pause LVGL timer handler and 1 s graph timer completely; `poll()` blocks on touch/WS/wake-pipe only, waking immediately on touch.
- [x] **M10.2 — Remove Blocking 900 ms HTTP Calls from Main Loop**
  - **Files:** `src/app/ps_app_loop.c`, `src/app/ps_app_sync.c`, `src/net/ps_http_async.c`
  - **Issue:** Console seeding (`/server/gcode_store`) and kinematics fetch currently block the main `poll()` loop for up to 900 ms.
  - **Fix:** Route both through `ps_http_async` so touch never freezes on reconnect.
- [x] **M10.3 — Benchmark Adaptive & 0-FPS Power on `.145`**
  - **Acceptance:** Record active FPS, idle CPU%, and blanked 0-FPS CPU% from `/proc/<pid>/stat` in `docs/BENCHMARKS.md`.

---

## M11 — Config Persistence & Live Hardware Settings (`P0` · `LIVE`)
Make every UI setting actually apply to hardware and survive restarts.

- [x] **M11.1 — Fix `picoscreen.cfg` Parser & Round-Trip Bugs**
  - **Files:** `src/config/ps_cfg.c`, `src/config/ps_cfg_write.c`, `config/picoscreen.cfg.example`
  - **Fix:** Resolve `[features] job_queue` vs `[modules] job_queue` collision (breaking round-trip); fix inverted validation-error message (`ps_cfg.c:250-252`); align example cfg default seed (`#3B82F6`).
- [x] **M11.2 — Atomic Production `ps_cfg_save()`**
  - **Files:** `src/config/ps_cfg_write.c`, `src/app/ps_app.c`
  - **Fix:** Write temp file + `fsync()` + atomic `rename()` to active `picoscreen.cfg` whenever the user changes a setting in UI (debounced or on commit).
- [x] **M11.3 — Wire Live Hardware Controls**
  - **Files:** `src/ui/screens/ps_system_display.c`, `src/app/ps_app.c`, `src/platform/ps_backlight.c`, `src/platform/ps_fbdev.c`, `src/platform/ps_evdev.c`
  - **Fix:** Backlight slider writes directly to `/sys/class/backlight/*/brightness`; Rotation (`0/90/180/270°`) updates `fbdev` + `evdev` rotation live; Auto-sleep (`Never/5m/10m/30m`) updates `ps_power` timers live; Motion level (`Full/Essential/Off`) updates `m3e_motion_set_mode()` live.

---

## M12 — Full System Subpages & Navigation Parity (`P1` · `LIVE`)
Bring the System hub and all subpages to full HTML reference coverage.

- [x] **M12.1 — Complete `Display & Theme` Subpage**
  - **Controls:** Dark/Light toggle, all **6 HTML M3 Seed swatches** (`Blue #3B82F6`, `Red #EF4444`, `Emerald #10B981`, `Amber #F59E0B`, `Violet #8B5CF6`, `Cyan #06B6D4`), Font selector, Rotation (`0/90/180/270°`), Backlight slider (`10–100%`), Material Motion (`Full/Essential/Off` + speed), Always-on Display / Sleep mode (`Always awake` / `Black screen` / `Always-on info` + `sleep_during_print` + `ambient_brightness` + `ambient_pixel_shift`).
- [x] **M12.2 — Complete `Safety & UI` Subpage**
  - **Controls:** Real E-STOP behavior (`Prompt` / `Safe` / `Hard` wired to `ps_intent_estop`), Touch Lock hold time (`2s` / `3s`), Fault Attention mode (`Off` / `Steady` / `3 pulses` / `Glow`), Log verbosity, Language selector, `Launch Setup Wizard` button, link to `Reliability & Recovery`.
- [x] **M12.3 — Add Missing Nested System Subpages**
  - **Reliability & Recovery** (linked from `Safety & UI` + offline banner): Connection status, `Reconnect`, `Firmware Recovery`, `Auto-reconnect` toggle + retry delay, `Event History` (last 100 events + `Acknowledge all`).
  - **Maintenance** (linked from `Host Health`): Service interval progress bars (`Carbon filter`, `Nozzle inspection`, `Motion lubrication`) + `Mark serviced` confirmation.
  - **Backup & Restore** (linked from `About`): Export/restore/reset `picoscreen.cfg` preferences (with confirmation + pre-reset backup).
  - **Help & Guide** (header `[📖]` button): Structured setup/safety/recovery quick-guide cards linking to their respective settings pages (stop routing Help to About).
- [x] **M12.4 — Fix `Power` & `Printers` Safety**
  - Add confirmation dialog to `Firmware Restart` (currently unconfirmed); unify `Power` modal on `ps_modal_open()`.

---

## M13 — First-Boot Setup Wizard (`P1` · `LIVE`)
Match the 5-step HTML first-boot wizard with persistent completion flag.

- [x] **M13.1 — Implement `src/ui/screens/ps_wizard.c/.h`**
  - **Step 1:** Welcome + Language selector.
  - **Step 2:** Screen Orientation (`0° / 90° / 180° / 270°` live preview).
  - **Step 3:** Network & Moonraker connection summary.
  - **Step 4:** Theme (`Dark` / `Light`) + 6 M3 Seed Color swatches (live retheme).
  - **Step 5:** Hardware summary (`Kalico · CoreXY · 1T · Moonraker :80`) + `Finish & Save`.
- [x] **M13.2 — Persistence & Relaunch**
  - Add `first_run_complete` boolean to `settings.def` / `picoscreen.cfg`; auto-show on first boot when `false`, and allow relaunch from `Safety & UI`.

---

## M14 — Hidden Developer Mode & Resource Optimizer Tab (`P1` · `LIVE`)
Match the HTML hidden Dev tab for live performance tuning and diagnostics.

- [x] **M14.1 — 5-Tap Unlock in `About`**
  - Tap version button (`v0.1.0`) 5 times within 2 s to unlock `Dev` nav item in `ps_shell.c` (with toast countdown + `Disable Dev Mode` button).
- [x] **M14.2 — Implement `src/ui/screens/ps_dev.c/.h`**
  - Performance profile selector (`Eco` / `Balanced` / `Full`) that updates feature toggles in one tap.
  - Qualitative CPU/RAM impact cards for: `show_graph`, `graph_history_pts`, `overview_mode`, `thumbnails`, `animations`, `motion_level`, `poll_rate_hz`, `changed_only`, `console_limit`, `debug_overlay`, `touch_targets`.
  - Live `picoscreen.cfg` preview box + real process RSS/PSS/CPU readout (from `ps_diag`).

---

## M14.5 — UX, Input, Theme & Connectivity Pass (`P1` · `LIVE`)
High-priority post-M14 UX/input/theme/connectivity pass, verified on `.145`.

- [x] **M14.5a — Touch smoothness, anti-scroll taps & idle CPU**
  - `lv_indev_set_scroll_limit(24)` / tuned `scroll_throw`, LVGL event-mode indev, 16 ms touch cadence, full evdev multi-SYN drain + immediate `lv_timer_handler()` on touch POLLIN.
  - Model fingerprint skips duplicate UI/model syncs; diag refresh only on changed values; idle awake CPU reduced from 5.18% to **1.2%**.
- [x] **M14.5b — Light-mode surfaces, scroll preservation & custom color**
  - Shared `m3e_style_apply_fill` role styles on screen/shell/nav/content + full style refresh on retheme; Light mode renders true light surfaces (captures `#FFFBF7` / `#DEE7E6`, no black).
  - Recursive scroll capture/restore in `ps_ui.c` preserves scroll across same-screen rebuilds/clicks; resets on tab switch.
  - 7th rainbow pill beside 6 seed presets in Display & Theme and Wizard Step 4, plus compact HSL Custom Seed Color modal (live swatch/hex preview, Apply/Cancel) retheme + persist `seed_color`; pixel-verified visible bands.
- [x] **M14.5c — Multi-printer manager (`printers.cfg`)**
  - Atomic max-8 profile store seeded from `moonraker_url`; System → Printers list with Active badge, Add/Edit/Rename/Delete confirm (last profile protected), and live Switch updating config + reconnecting Moonraker WS without restart.
- [x] **M14.5d — Real Wi-Fi selector & network config**
  - Bounded no-shell `wpa_cli`/`ip` backend (split cmd/parse/cache modules); cached non-forking status, refresh only on first build/explicit actions; live scan list (SSID, signal %, security, Connected), Connect modal with full alphanumeric touch keyboard + Disconnect, DHCP/Static IP/Gateway + DNS Auto/Custom editing, explicit unavailable notices.
- [x] **Verification & QA** — `clang-format` clean, host `eco` build clean, **18/18** CTest incl. `test_net_wifi` + rainbow pixel checks, `check-ui-refs.py` 0 failed; armv7/balanced deployed to `.145` (binary SHA-256 `afa6865a…4eea3af`), captures `/tmp/opencode/deploy-m14.5-final/display-theme-final.png` & `wizard-step4-rainbow-final.png` plus prior evidence; idle CPU 1.2%, VmRSS 1888 kB / PSS 1876 kB; reviewer `PASS (100%)`.

---

## M15 — Global Overlays & Safety UX (`P1` · `LIVE`)
Implement all missing full-screen overlays from the HTML reference.

- [x] **M15.1 — Hold-to-Unlock Screen Lock Overlay (`src/ui/ps_overlays.c`)**
  - Fix `PS_INTENT_SCREEN_LOCK` handling (local UI overlay, not rejected as backend error).
  - Full-screen dark scrim with centered lock button + circular progress ring driven by `touch_lock_hold_ms` (`2.0s` / `3.0s`).
- [x] **M15.2 — Sleep / Ambient (AOD) Overlay**
  - When `ambient_mode = black`: pure black 0-FPS screen (`FBIOBLANK`), tap anywhere wakes (swallowing the wake tap).
  - When `ambient_mode = aod`: dimmed black screen showing clock, printer status, active print ETA/progress, Tool/Bed temps, and anti-burn-in pixel shift every 60 s.
- [x] **M15.3 — Fault Attention Overlay & Persistent Offline Banner**
  - Persistent top red banner when Moonraker WS disconnects or Klippy enters `shutdown` (tapping opens `Reliability & Recovery`).
  - Full-screen fault attention overlay on E-STOP / firmware shutdown / runout with temporary 100% brightness override and tap-to-acknowledge.
- [x] **M15.4 — Hold-to-Wobble Default Reset**
  - Wire `m3e_hold_button` (~450 ms hold) on settings buttons to prompt `"Reset to default?"`.
  - Implemented: `ps_overlays` + lock/AOD/fault modules, local lock intercept, persistent offline banner, 450 ms hold with click suppression, `ps_modal_reset` on Display/Safety segments, backend klippy/black/AOD/fault power paths, and M15 tests/snapshots. Deployed `.145` armv7/balanced binary SHA-256 `5cff1d7c…53c8`; idle CPU 1.60%, VmRSS 1944 kB / PSS 1932 kB, 1 thread; reviewer PASS (100%).

---

## M16 — Home, Spools & Print Functional Parity (`P1` · `LIVE` / `HOST`)
Close all remaining functional gaps on the 3 main operational tabs.

- [x] **M16.1 — Home `overview_mode` Fallback (`LIVE`)**
  - When `show_graph = false`, render the selected replacement panel (`None` expands quick card, `Printer status`, `Quick actions`, or `Host status`).
- [x] **M16.2 — Print Folder Navigation & Breadcrumbs (`LIVE`)**
  - Parse `/` subdirectories from `/server/files/list?root=gcodes`, render `Root / subfolder` breadcrumb bar and folder cards cleanly.
- [x] **M16.3 — Queue & History Statistics Modal (`LIVE`)**
  - Enable the currently disabled `Statistics` button in `ps_print_queue.c`: compute total jobs, completed count, success rate %, total print time, and total filament from Moonraker history.
- [x] **M16.4 — Active Print `Exclude Object` Modal (`HOST` / `LIVE` during sliced print)**
  - Wire the disabled `Exclude` button in `ps_print_active.c` to a real `ps_modal_exclude.c` list/2D map populated from `exclude_object.objects`, submitting `ps_intent_exclude_object` with confirmation.
- [x] **M16.5 — Alerts Acknowledge / Clear (`LIVE`)**
  - Wire `Alerts` modal to real event history with `Acknowledge` action instead of a no-op dismiss.
- [x] **M16.6 — Spools Enhancements (`HOST` until Spoolman has spools)**
  - Add custom color picker / full 13-swatch grid, infinite spool group cycle, multi-tool filter pills, and MMU path status modal (`Prep`/`Hub`/`Tool`/`Buffer`) when `PS_CAP_MMU` or `PS_CAP_AFC` is present.

---

## M17 — Console, Tune & Calibrate Deep Parity (`P1` · `LIVE`)
Wire live telemetry and Kalico-specific tuning controls.

- [x] **M17.1 — Live `Tune` Telemetry & Steppers (`LIVE`)**
  - Subscribe to `extruder.pressure_advance`, `toolhead.max_accel`, and `toolhead.max_velocity` in `ps_session_merge.c`.
  - Replace `"--"` stubs in `ps_console_tune.c` with real live values and working `-`/`+` steppers (`SET_PRESSURE_ADVANCE`, `SET_VELOCITY_LIMIT`).
  - Implemented: bounded WS + legacy query parsing (finite/ranged, malformed rejection), subject-bound live values, clamped steppers emitting intents; verified `.145` loopback QA PA 0.04→0.05, accel 3000, velocity 300.
- [x] **M17.2 — Kalico MPC Filament Feedforward Card (`LIVE` on Kalico)**
  - Show `PLA (1.80)`, `PETG (2.20)`, `ABS/ASA (2.40)` buttons emitting `MPC_SET HEATER=extruder FILAMENT_HEAT_CAPACITY=...` when `Kalico` + `MPC` are active.
  - Implemented/verified: conditional on Kalico + `PS_CAP_MPC`, emits exact MPC_SET commands; PID fallback retained.
- [x] **M17.3 — Real Bed Mesh Data & Profiles (`LIVE`)**
  - Replace synthetic Bed Mesh preview in `ps_console_calibrate.c` with real `bed_mesh.probed_matrix` / `profile_name` from Moonraker, plus `Load` / `Clear` profile actions.
  - Implemented/verified: real 2..9×2..9 matrix (full 9×9 points drawn), profile label, empty state, `Load`/`Clear`/`Probe` gcode intents; `.145` QA confirmed 4×4 and varied 9×9 mesh, tab persistence across refresh.
- [x] **M17.4 — Console G-Code Autocomplete (`LIVE`)**
  - Show up to 4–5 tap-to-complete suggestion chips above the console input when typing a command prefix.
  - Implemented/verified: full alphanumeric/symbol console keyboard, permanently reserved 30px row (zero layout shift), prefix chips up to 5, tap fills input; `.145` QA typed `BED_` and filled `BED_MESH_CALIBRATE`.

---

## M18 — Network, Security & Platform Hardening (`P2` · `LIVE` / `HOST`)
Fix all low-level bugs flagged in the `src/net/` and `src/platform/` audit.

- [x] **M18.1 — WebSocket & HTTP Client Fixes (`src/net/`)**
  - Replace weak LCG/time WS key/mask RNG with `/dev/urandom` (`getrandom()`).
  - Fix `ps_ws_send_*` ignoring timeout args and returning `OK` on `INCOMPLETE`.
  - Handle JSON-RPC `result: null` cleanly instead of treating it as a protocol error.
  - Fix `ps_files_fetch_thumbnail` encoding `/` as `%2F`; add CR/LF header injection checks on Bearer tokens in files/spools/updates fetchers; fix update-state double assignment.
  - Add unit tests for `ps_http_async`, `ps_spools_net`, and `ps_updates_net`.
  - Implemented/verified: `getrandom()`/`/dev/urandom` entropy error-propagating for handshake Key + frame mask (mask_counter removed); timeout_honoring bounded WS send propagating INCOMPLETE/TIMEOUT/IO; present `result:null` accepted, missing result protocol error; segment-preserving thumbnail path; token CR/LF+oversize rejection in fetchers/HTTP; single coherent update state derivation; new loopback tests `http_async`/`spools_net`/`updates_net` + ws/ws_cmd/files coverage.
- [x] **M18.2 — Platform `evdev` & `fbdev` Hardening (`src/platform/`)**
  - Handle `SYN_DROPPED` and `EOF` cleanly in `ps_evdev.c`; log/surface `EVIOCGABS` failure.
  - Add 5-point touch calibration overlay + persisted calibration bounds (`min_x/max_x/min_y/max_y`) in `picoscreen.cfg`.
  - Add memory-surface size overflow check in `ps_fbdev.c`.
  - Implemented/verified: `SYN_DROPPED` resets all touch state/pending until fresh `SYN_REPORT`; EOF closes/fails device cleanly; EVIOCGABS failures log axis+errno and `ps_evdev_open` closes fd/returns IO (single-touch fallback fd-safe); `raw_x/raw_y` events + validated `ps_evdev_set_calibration`; `[touch]` min_x/max_x/min_y/max_y config persisted/applied startup+`cfg_set` live; `ps_calibration` 5-target rotation-aware overlay least-squares bounds fit + Display & Theme `Calibrate touch` action; fbdev memory-surface overflow reject `PS_ERR_TOO_LARGE`. Device persistence verified `[touch] 0/532/0/300` then config restored. Captures `/tmp/opencode/deploy-m18/` and `deploy-m18-fix/`.
- [x] **M18.3 — Clean Dead Code (`libs/m3e/`)**
  - Either wire `m3e_hct.c` or remove unused dead code so binary size stays minimal.
  - Implemented/verified: removed unused `m3e_hct.c/.h` + CMake entry and updated color contracts/catalog; no references remain.
- Verification: full CTest 21/21 PASS incl `http_async`/`spools_net`/`updates_net`; clang-format clean; eco build clean; `test_ui` render PASS incl `m18-calibration`; `check-ui-refs.py` 0 failed; deployed `.145` armv7/balanced archive SHA-256 `efd3e6a1…bcf59` binary SHA-256 `17fcb289…8feda` (static ARM musl stripped, no `DT_NEEDED`/`INTERP`), config restored `8c95c83d…31ca2f`, PID 13513 threads 1, Moonraker ready, idle CPU 1.40% / VmRSS 2424 kB / PSS 2412 kB; strict GLM-5.3 reviewer PASS (100%).

---

## M19 — Hardware-Blocked / Optional Integrations (`P3` · `HOST` / Future Hardware)
Items that **cannot be live-tested on `192.168.178.145`** without additional hardware or OS changes; keep cleanly gated behind capability flags:

- [x] **M19.1 — Chamber Heater & Thermistor** (`PS_CAP_CHAMBER` = 0 on `.145`).
  - Audited existing capability-gated chamber parse/merge/query, Home tile, graph series, temp-dialog `Chm` pill with 70 °C bounds; added chamber fixtures/parse+merge+validation tests and host snapshots; absent hardware degrades cleanly.
- [x] **M19.2 — AFC / MMU Multi-Lane & Multi-Tool (`T1`–`T9`)** (`.145` is 1T direct drive; also fix `SELECT_TOOL` to accept `PS_CAP_AFC` alongside `PS_CAP_MMU`).
  - `SELECT_TOOL` validation now accepts `PS_CAP_MMU` or `PS_CAP_AFC` (AFC-only tests + `T1` serialization); multi-lane/tool filter pills, path modal, two-row Spools toolbar and host slots verified with mock 2-tool lanes.
- [x] **M19.3 — Camera Modal & Timelapse** (`PS_CAP_CAMERA` = 0 on `.145`).
  - Added capability/module-gated `ps_modal_camera` (Toolhead/Overview, honest `No live stream configured`, zoom/rotate/flip/mirror/refresh, timelapse on/off, capture/requires timelapse, reset frames) wired from Home; webcam/camera capability detection + snapshots.
- [x] **M19.4 — USB Drive Hot-Plug Tab & Banner** (requires BusyBox mount watcher + USB stick).
  - Bounded `/proc/self/mounts` watcher + env override, async `/server/files/list?root=usb`, Print third `USB` tab with files/empty/fallback, 5 s layout-reserved shell-strip insertion banner opening Print→USB; compact Home quick card adjusted so all actions remain visible below banner; offline tests/device QA with fake mount/root.
- [x] **M19.5 — TLS / HTTPS (`pro` & `full` tiers)** (mbedTLS integration; `.145` uses plaintext HTTP `:80`).
  - Tier-gated `https://` parsing, optional CMake mbedTLS detection (`PS_HAVE_MBEDTLS`), guarded SNI/cert-verified nonblocking `ps_tls`, sync/async HTTP wiring, honest `PS_ERR_UNSUPPORTED` without engine; WSS explicitly rejected without plaintext downgrade; host tier/URL/HTTP/WS tests.
- [x] **M19.6 — Filament Dryer Modal** (hardware/Moonraker accessory dependent).
  - `PS_CAP_DRYER` detection, gated Spools `Dryer`/`Drying <t>C` toolbar entry, modal presets PLA 45°C 4h / PETG-TPU 55°C 6h / ABS-ASA 65°C 6h / PA-PC 75°C 8h, bounded `DRYER_START`/`DRYER_STOP` gcode + toasts, hidden gracefully when absent; host/device fake-capability QA.

---

## M20 — Final Release Matrix, Reboot Persistence & Merge to `main` (`P1` · `LIVE`)
- [x] **M20.1 — Full Gate & 15-Bundle Release Rebuild**
  - Run `/check` (`clang-format --dry-run --Werror`, Release builds, ASan/UBSan Debug CTest, `scripts/check-ui-refs.py`).
  - Rebuild all 15 static `musl` bundles (`armv7`/`aarch64`/`mipsel` × 5 tiers) and verify `SHA256SUMS` + byte reproducibility.
  - Implemented/verified: format clean (src/tests/libs/m3e); Release build + CTest 21/21 PASS; ASan/UBSan Debug build + CTest 21/21 PASS (leak detection on); `test_ui` render PASS; `check-ui-refs.py` 0 failed; fixed GCC `format-truncation` folder-path compose in `ps_print_folders.c`; all 15 static musl bundles rebuilt from final commit, `SHA256SUMS` verified, second packaging run byte-identical (static stripped no `DT_NEEDED`/`INTERP`, ARM/AArch64/MIPS verified).
- [x] **M20.2 — Optional Reboot Persistence Hook on `.145`**
  - Add clean `/etc/init.d/picoscreen` boot hook (stopping `grumpyscreen` cleanly) if desired so PicoScreen survives power cycles.
  - Implemented/verified: persistent `/etc/rc5.d/S97picoscreen -> ../init.d/picoscreen` installed after vendor `S96gui-switcher` in `/etc` overlay (init script unchanged hash `e00c3200…b9c4`); current service health verified (PID 22876, 1 thread, fb0 blank 0, grumpyscreen stopped, Moonraker `:80` ready); actual power-cycle not exercised; documented in `docs/DEPLOY.md`.
- [x] **M20.3 — Final Documentation & Local Merge**
  - Update `docs/BENCHMARKS.md` and `docs/PLAN.md` with final RSS/PSS/adaptive-FPS/0-FPS numbers.
  - Fast-forward/merge `feat/ui-m3-expressive` onto local `main` (do not push until explicitly requested).
  - Implemented/verified: `docs/BENCHMARKS.md` final M14.5–M19 telemetry + adaptive/0-FPS notes, `docs/PLAN.md` final measured status/resolved decisions, `docs/STATUS.md` M20 row/notes; `feat/ui-m3-expressive` fast-forward merged into local `main`; nothing pushed.