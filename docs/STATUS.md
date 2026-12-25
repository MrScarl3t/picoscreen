# PicoScreen Status

Phase 0-4 migration complete (2026-12-25): `libs/m3e/` is retired and active UI
code composes locked `third_party/m3_factory/` v1.5.0 (pinned by
`third_party/m3_factory.sha256`; upstream PR workflow), first-party widgets in
`src/ui/widgets/`, the pure-C palette in `src/core/ps_ui_palette.{c,h}`, and the
PNG writer in `src/ui/ps_ui_png.{c,h}`. Cohesion-based modularity replaced the
300-line cap (zero mutual C-file call pairs), `src/ui/` enforces zero raw
`lv_obj_set_style_*`/hex outside shrink-only legacy caps (currently empty), and
Phase 4 closes audit items T-01..T-12, S-19, and T31 capture fixes with the full
eco/ASan/UBSan/balanced exit gate. Historical milestone entries below are kept
as written.

Hardware pass (2026-12-22): `0.0.30` Full builds for Elegoo Centauri Carbon 2
and Creality K1 Max were installed with matching executable and build-info
hashes. The K1 Max boot handoff was started successfully, but reboot
persistence has not been exercised. The printer configurations and Moonraker
registration were retained. Moonraker's cached managed-component version
still displays `v0.0.29` on both devices; the installed executables and
adjacent build identities are `0.0.30`. The camera modal reported snapshots
unavailable on both devices; Moonraker reported two configured webcams on the
Centauri Carbon 2 and one on the K1 Max. On the Centauri Carbon 2, requested
and actual brightness both tracked 10 and 100 with backlight power on, but
PWM duty was unavailable because the channel was not exported and debugfs was
not mounted. Visible panel dimming remains unverified.

Packet 06 and Packet 11 follow-up (2026-12-22). Balanced Release passed
42/42 tests including package verification, and Debug ASan/UBSan passed 41/41
with leak detection. The UI test was rerun on each build following fixture
corrections. Source policy and i18n checks passed, and UI references passed
all 31 checks. The SHA-verified armv7 and mipsel Balanced build was installed
and the Home, Updates and Print Active framebuffers were checked on both
devices. See [Packet 06 device verification](BENCHMARKS.md#packet-06-device-verification-2026-12-22).

Structural overhaul (2026-12-20): The production UI facade, configuration
parsers, HTTP/WebSocket helpers, Wi-Fi, M3E, and simulator modules have been
split into bounded components. The configuration and layout writers share one
atomic replacement implementation. The offline source policy check passes,
and the first integration run passed all 39 functional tests. Release,
sanitizer, snapshot, package, and hardware checks were still pending at
that milestone. The current Stable and Beta manifests are reachable and pass
PicoScreen's parser for all 24 architecture and tier combinations. The
previously reported in-app manifest check failure still needs an on-device
recheck.

M22 updater verification (2026-12-19): Release and ASan/UBSan each passed 38/38
tests excluding the separate package test. The armv7/mipsel/x86_64 balanced and
full-custom packages passed reproducibility checks. Both printers run the updated
balanced build on Home: Elegoo Centauri Carbon 2 used 1240 kB RSS, 1228 kB PSS and 0.8% CPU;
Creality K1 Max used 2328 kB RSS, 2324 kB PSS and 0.5% CPU (10-second samples).
The unified Updates view and channel selector rendered without label wrapping
or clipping on both displays. The manifest update check reported a failure on
both devices during this verification.

Updated: 2026-12-22
Branch: `main`
Hardware: Elegoo Centauri Carbon 2 (armv7l, 532×300) and Creality K1 Max (mips, 480×800 raw, 800×480 with rotation).

## v0.0.22 Moonraker integration

From the verified Stable bundle, enable registration on an existing install
with the correct path to the host's Moonraker config:

```sh
sh install.sh --prefix /user-resource/picoscreen --upgrade --with-moonraker-updater --moonraker-config "$HOME/printer_data/config/moonraker.conf" --yes
```

Use the bundle matching the installed build, or run the ordinary upgrade first.

Equivalent manual registration for BusyBox/init.d, with the matching Stable
bundle's `release_info.json` in the prefix:

```ini
[update_manager picoscreen]
type: zip
channel: stable
repo: MrScarl3t/picoscreen
path: /user-resource/picoscreen
persistent_files:
    etc
    var
is_system_service: False
```

Restart Moonraker to load the configuration, then verify the component in
PicoScreen or a Moonraker-compatible web interface. Restart the display service manually after
the ZIP update on BusyBox/init.d. See [INSTALL.md](INSTALL.md) for systemd
and channel handling. Stable v0.0.22 registration was verified on Elegoo Centauri Carbon 2 and Creality K1 Max.
The live ZIP upgrade to v0.0.23 requires separate approval.

## Latest Verified Pass (2026-12-17)

- **M22 Part 1 — full `dp` typography & full-bleed overlay media tiles:** dense
  type ladder at `scale_pct >= 120` (`CAPTION`/`LABEL` 16, `BODY` 18, `TITLE`
  22; Montserrat 18/22 enabled), scaled Home tile badges/spacing with compact
  `COOLDOWN` fully visible, smart-shortened Home title in a floating 80% opacity
  caption pill, and full-bleed Print 3×2 thumbnails (94–96% of tile, top-left
  type badge clear of scrollbar, bottom rounded 80% opacity scrim). Host gates:
  `clang-format` clean, Release `test_ui`/`test_m3e`/`test_layout` PASS,
  `check-ui-refs.py` `0 failed`. Live QA: Elegoo Centauri Carbon 2 armv7 balanced PID 1437,
  VmRSS 832 kB / PSS 820 kB, 0.7% idle CPU; Creality K1 Max mipsel balanced PID 10248,
  VmRSS 2264 kB / PSS 2260 kB, 0.599% idle CPU; both running live, Moonraker
  ready/standby. Captures `archived-qa/m22-qa/`; strict reviewer PASS (100%).
- **Full `dp` scaling + 3×2 file grid:** 532×300 3.5" panels render at 100%;
  800×480 rotated 4.3" panels render at 124% `dp` scale, with typography,
  spacing, icons, touch targets, and the Auto-Fit 3×2 file grid scaled
  together.
- **Device telemetry:** armv7 (532×300, 3.5") **1040 kB VmRSS (~1.02 MiB)**,
  **1020 kB PSS**, **0.70% idle CPU**, 1 thread, **0 runtime dependencies**.
  mipsel (800×480 rotated, 4.3", 124% `dp`) **2256 kB VmRSS (~2.20 MiB)**,
  **2252 kB PSS**, **0.60% idle CPU**, **736 kB Private_Dirty**, 1 thread,
  **0 runtime dependencies**.
- **Verification matrix:** full unit tests (Release CTest), ASan/UBSan
  leak-free soak, UI layout reference suite (`test_ui` renders and
  `check-ui-refs.py`), and byte-reproducible static `musl` bundles (15
  ISA × tier archives with identical `SHA256SUMS` on repeat builds).

## Milestones

| Milestone | Status | Verified on Elegoo Centauri Carbon 2 | Notes |
| --- | --- | --- | --- |
| M0–M8b | Done | Yes | Toolchain, core/net/config/platform baseline, 15 static musl bundles, Elegoo Centauri Carbon 2 qualification (Kalico/Cosmos, `PS_MAX_OBJECTS=192`, `FBIOBLANK` unblank, `dim_level: 40`, RSS 2.5 MiB) and UI alignment passes 1–3. |
| M9 | Done | Yes | Critical on-device bugfixes (`P0` LIVE): system subpages full-height/scroll, MCU+Host home graph series (incl. Kalico `temperature_host mainboard`) and sync Y-axis, spool Swap/atomic active_id, shared preheat presets, fans bounds guard, core/app hygiene. armv7 balanced; RSS 2.2 MiB, CPU ~6.6%. |
| M10 | Done | Yes | Adaptive 33 ms active / 500 ms idle ticks, 0-FPS dark sleep with paused LVGL + graph timers, async console/kinematics seeding, M3 Expressive auto-dismiss command toast with duplicate-toast fix. armv7 balanced; RSS 2.3 MiB, idle CPU 6.25%, blanked 0.93%. |
| M11 | Done | Yes | Config round-trip fixes (`job_queue` module alias under `[features]`/`[modules]`, validation message, seed example), atomic debounced `ps_cfg_save()` (temp+fsync+rename), live backlight/rotation/auto-sleep/motion controls verified via injected touch on Elegoo Centauri Carbon 2; armv7 balanced; RSS 2.3 MiB (VmRSS 2344 kB / PSS 2332 kB), idle awake CPU 5.53% (from 6.25%). Graph skip-unchanged guard applied; see residual CPU note below. |
| M12 | Done | Yes | Full System hub parity: Display & Theme (6 seeds, font, motion speed, always-on/sleep/ambient controls), Safety & UI (real E-Stop mode, touch lock, fault attention, log/language, wizard hook, reliability link), nested Reliability & Recovery / Maintenance / Backup & Restore / Help & Guide pages, canonical 100-event ring, and Power modal unify + Firmware Restart confirmation. armv7 balanced; VmRSS 2376 kB / PSS 2364 kB, idle awake CPU 5.38%; config font persistence verified via touch and restored. |
| M13 | Done | Yes | First-boot 5-step wizard on `lv_layer_top`: Welcome with 17-greeting ticker + EN/NL/DE/FR/ES, orientation cards with phone glyphs/live rotation, Network & Moonraker summary, Night/Day theme + 6 M3 seed swatches live retheme, Typography + detected summary (`Kalico • CoreXY • 1T • Moonraker`) + Finish & Save toast; `first_run_complete` persisted in `[ui]`, auto-open on false, relaunch from Safety & UI. Device captures under `qa/deploy-m13/m13-fix2-*`. armv7 balanced binary SHA-256 `3ac5b678…f2c45`; VmRSS 2380 kB / PSS 2368 kB, CPU 5.00%, 1 thread. |
| M14 | Done | Yes | Hidden Dev mode: About version button 5-tap unlock within 2 s with HTML toast countdown, amber `Dev` nav item with code-brackets icon (`ps_shell.c` hide/role), red `Disable Dev Mode`; `ps_dev.c` + `ps_dev_cards.c` (<=300 lines, 0 raw styles/hex) with Eco/Balanced/Full profile selector updating feature toggles, 11 qualitative CPU/RAM impact cards, live `picoscreen.cfg` preview via provider + Export CFG, real RSS/PSS/CPU from `ps_diag` (now all tiers); fixed model-sync active-screen reflow resetting scroll. armv7 balanced binary SHA-256 `e2e467a9…23eb2`; VmRSS 1932 kB / PSS 1920 kB, CPU 5.18% baseline, 1 thread. Reviewer PASS (100%). |
| M14.5 | Done | Yes | UX/Input/Theme/Connectivity pass: touch scroll_limit 24/tuned throw, event-mode indev + 16 ms drain/immediate timer, model fingerprint & diag change gating (idle CPU 5.18% → 1.2%); shared fill-style light surfaces + full retheme refresh; recursive scroll preservation across same-screen rebuilds; 7th rainbow seed pill in Display & Theme + Wizard Step 4 with compact HSL custom color modal (retheme + persist `seed_color`, pixel-verified bands); `printers.cfg` atomic max-8 store seeded from `moonraker_url` with Printers list/Active badge/Add/Edit/Delete/last guard + live WS Switch; bounded no-shell `wpa_cli`/`ip` WiFi backend split cmd/parse/cache with cached non-forking status, live scan (SSID/signal/security/Connected), Connect modal full alphanumeric keyboard + Disconnect, DHCP/Static IP/Gateway + DNS config, unavailable notices; docs ARCHITECTURE/M3E_CATALOG/WIDGET_GUIDE updated. Captures `qa/deploy-m14.5-final/display-theme-final.png` & `wizard-step4-rainbow-final.png` plus prior QA dirs `qa/deploy-m14.5/`, `-fix/`, `-fix2/`, `-fix3/`. armv7 balanced archive SHA-256 `79dbc53b…1f05fad`, binary SHA-256 `afa6865a…4eea3af`; config restored SHA `8c95c83d…31ca2f`; VmRSS 1888 kB / PSS 1876 kB, idle CPU 1.2% (6 ticks/5 s), 1 thread; CTest 18/18 incl `test_net_wifi` + rainbow pixel checks; reviewer PASS (100%). |
| M15 | Done | Yes | Global overlays and safety UX: local hold-to-unlock lock overlay with 2/3s ring/hold timer and toast; black 0-FPS FBIOBLANK sleep with framebuffer clear/wake redraw and swallowed wake tap; opaque AOD overlay (clock/status/ETA/progress/Tool+Bed temps/60s anti-burn-in shift); persistent top offline/Klippy-shutdown banner (tap opens Reliability & Recovery); full-screen fault attention overlay on E-STOP/firmware shutdown/runout with 100% brightness override and tap ack; 450 ms hold-to-wobble reset modal (`Reset to default?`) wired to Display & Safety setting segments with click suppression; klippy state sync + cfg reset provider. Captures under `qa/deploy-m15/`, `qa/deploy-m15-fix/`, `qa/deploy-m15-fix2/`. armv7 balanced binary SHA-256 `5cff1d7c…53c8`; VmRSS 1944 kB / PSS 1932 kB, idle CPU 1.60%, 1 thread; CTest 18/18. Reviewer PASS (100%). |
| M16 | Done | Yes | Home overview fallback (`show_graph=false`: None expands quick card, Printer status, 2x2 Quick actions, Host status + Host health nav); Print folder browser with `Root / subfolder` single-line scrollable breadcrumbs, derived folder cards/counts, current-dir filtering, relative paths preserved for Print/Queue; async bounded Moonraker history fetch (`/server/history/list?limit=12`) and enabled Statistics modal (total/completed/success rate/time/avg/filament); exclude_object.objects bounded 32 parse/sync + real Exclude Object modal with 2D build-plate map/list and confirmation before `ps_intent_exclude_object`; Alerts modal wired to event history with Acknowledge (`ACK_EVENTS`) + toast and Reliability & Recovery entry; Spools 13-swatch grid + HSL custom color modal, infinite group cycle Off/Group A/B/C, multi-tool filter pills, MMU Path status modal gated on `PS_CAP_MMU`/`PS_CAP_AFC`. Captures `qa/deploy-m16/` and `qa/deploy-m16-fix/`; armv7 balanced archive SHA-256 `c887a9ee…6c5`, binary `aaa1df26…7a66`; restored config SHA-256 `8c95c83d…2f`; PID 32066, threads 1, VmRSS 1868 kB / PSS 1856 kB, idle CPU 1.80%; Moonraker ready; CTest 18/18; Reviewer PASS (100%). |
| M17 | Done | Yes | Console, Tune & Calibrate deep parity: bounded snapshot parsing (WS + legacy query) of `extruder.pressure_advance`, `toolhead.max_accel`/`max_velocity`, `bed_mesh.probed_matrix`/`profile_name` (9×9 max, validated); live subject-bound Tune cards with clamped PA/accel/velocity steppers emitting `SET_PRESSURE_ADVANCE` / `SET_VELOCITY_LIMIT`; conditional Kalico+MPC feedforward PLA/PETG/ABS-ASA buttons (`MPC_SET`); real Bed Mesh pane with full 9×9 matrix, profile label, empty state, Load/Clear/Probe; Console full alphanumeric/symbol keyboard, permanently reserved 30px autocomplete row up to 5 prefix chips tap-to-fill, persistent main/calibrate tabs. Captures `qa/deploy-m17/`, `deploy-m17-fix/`, `deploy-m17-fix2/`, `deploy-m17-fix3/`; armv7 balanced archive SHA-256 `17e237a4…dbe3`, binary `1079b4c7…f26b`; restored config SHA-256 `8c95c83d…2f`; PID 8597, threads 1, VmRSS 1980 kB / PSS 1968 kB, idle CPU 1.40%; Moonraker ready; CTest 18/18; Reviewer PASS (100%). |
| M18 | Done | Yes | Network/security/platform hardening: WS key+mask entropy via `getrandom()`/`/dev/urandom` with error propagation, timeout-honoring WS send propagating INCOMPLETE/TIMEOUT, JSON-RPC `result:null` accepted/missing rejected, segment-preserving thumbnail path, Bearer token CR/LF+oversize rejection in files/spools/updates + HTTP, single update-state derivation; evdev `SYN_DROPPED`/EOF/EVIOCGABS failure handling + raw coords + validated calibration spans, fbdev memory-surface overflow rejection; `[touch]` min_x/max_x/min_y/max_y settings + startup/live apply; `ps_calibration` 5-point rotation-aware overlay (least-squares fit, SAVE_CONFIG, toast) + Display & Theme `Calibrate touch`; removed dead `m3e_hct.c/.h`; docs updated. New offline tests `test_http_async`/`test_spools_net`/`test_updates_net` + platform/cfg/ui/ws coverage. Captures `qa/deploy-m18/` & `qa/deploy-m18-fix/`; armv7 balanced archive SHA `efd3e6a1…bcf59`, binary `17fcb289…8feda`; restored config `8c95c83d…31ca2f`; PID 13513 threads 1, VmRSS 2424 kB / PSS 2412 kB, idle CPU 1.40%; CTest 21/21; Reviewer PASS (100%). |
| M19 | Done | Yes | Hardware-blocked / optional integrations capability-gated and verified via offline tests, host snapshots, and Elegoo Centauri Carbon 2 loopback fake-Moonraker/mock-mount QA: chamber audit + fixtures/validation/snapshots; `SELECT_TOOL` accepts `PS_CAP_MMU` or `PS_CAP_AFC` (AFC-only tests, multi-lane/tools toolbar/path); `ps_modal_camera` + capability detection (honest `No live stream configured`, timelapse/frame controls, Home wiring); USB `/proc/self/mounts` watcher + async `root=usb` list + Print `USB` tab + layout-reserved 5 s shell-strip banner opening Print→USB + compact Home quick-card fit; optional tier-gated mbedTLS `ps_tls` with sync/async HTTPS wiring, honest unsupported without engine, WSS rejected pre-socket; `PS_CAP_DRYER` + Spools Dryer/Drying entry + modal presets + bounded `DRYER_START`/`DRYER_STOP`. Docs ARCHITECTURE/M3E_CATALOG/WIDGET_GUIDE updated. Captures `qa/deploy-m19/`, `deploy-m19-fix/`, `deploy-m19-fix2/` (`usb-banner-quickcard-fixed2.png`, `tap-early2.png`/`tap-early3.png`, `spools-toolbar-fixed2.png`, `final-home-m19-fix2.png`). armv7 balanced archive SHA-256 `7d251809…4e42fd5`, binary `a8e87960…52fc2e7`; restored config SHA-256 `8c95c83d…31ca2f`; PID 22876, threads 1, VmRSS 2544 kB / PSS 2532 kB, idle CPU 1.40%; Moonraker ready; CTest 21/21; strict reviewer PASS (100%). |
| M20 | Done | Yes | Final release matrix, reboot persistence, local merge (`P1` LIVE). Full gate PASS: `clang-format --dry-run --Werror`, eco Release build, ASan/UBSan Debug CTest 21/21 (leak detection on), Release CTest 21/21, `test_ui` render PASS, `check-ui-refs.py` RESULT 0 failed (fixed GCC `format-truncation` in `ps_print_folders.c` folder path compose). Rebuilt all 15 static musl bundles (`armv7`/`aarch64`/`mipsel` × `ultra-eco`/`eco`/`balanced`/`pro`/`full`) with `SHA256SUMS` verified and byte-reproducible second packaging run (identical manifests). Installed persistent `/etc/rc5.d/S97picoscreen -> ../init.d/picoscreen` boot hook on Elegoo Centauri Carbon 2 after `S96gui-switcher`, service healthy (no reboot exercised). Updated `docs/BENCHMARKS.md` (M14.5–M19 RSS/PSS/CPU/adaptive-FPS/0-FPS table), `docs/PLAN.md` (final measured status + resolved open decisions), `docs/DEPLOY.md` (reboot hook). Fast-forward merged `feat/ui-m3-expressive` into local `main` (not pushed). |
| M21 | Done | Yes | Final UX/touch/diagnostics pass and v0.0.1 release: touch FIFO/deadzone/touch targets + nav return stack/tab memory; Spoolman ring/sort/pick/remaining g/m; Print metadata/thumbnails/search×/density + `job_queue` gating; Console 4-tab Calibrate/Macros/Tune unclipping with raw `printer.cfg` `#*# key = value` calibration overrides and MPC capability detection; full Updates list in balanced; wizard `job_queue` notice + Tips & Tricks tour; M3 media-tile pass with true transparent RGB565A8 thumbnails (96x96 balanced tiles, 13-slot cache), frameless rendering, buttonless Print/USB/Folders tiles and unified File Actions/USB popups, maximized transparent Home library preview; fixed LVGL heap OOM on thumbnail-heavy Print screens by moving per-widget thumb buffers to libc `malloc`/`free` and making the cache buffer one aligned contiguous union. Dual-printer QA PASS on Elegoo Centauri Carbon 2 (armv7) and Creality K1 Max (mipsel); all 15 bundles reproducible; strict reviewer PASS (100%). |
| M22.1 | Done | Yes | Complete `dp` typography scaling + full-bleed overlay media tiles: dense type ladder at `scale_pct >= 120` (`CAPTION`/`LABEL` 16, `BODY` 18, `TITLE` 22; Montserrat 18/22 enabled); compact Home tile badges/spacing with `COOLDOWN` fully visible; smart Home title (`base miffy box`, `pollydingk1m`) in floating 80% opacity pill + full-bleed preview; Print 3×2 full-bleed thumbnails (94–96% tile) with top-left type badge and bottom 80% opacity rounded scrim. Release `test_ui`/`test_m3e`/`test_layout` PASS, `check-ui-refs.py` `0 failed`. Live QA Elegoo Centauri Carbon 2 armv7 balanced PID 1437: VmRSS 832 kB / PSS 820 kB / 0.7% idle; Creality K1 Max mipsel balanced PID 10248: VmRSS 2264 kB / PSS 2260 kB / 0.599% idle; both left running live, Moonraker ready/standby. Captures `archived-qa/m22-qa/`; strict reviewer PASS (100%). |

## M11 Idle CPU Residual Note

The trivial skip-unchanged guard in `src/ui/screens/ps_home_graph.c` stops flat temperature samples from pushing into `m3e_graph_push_series()` (no chart invalidation/flush), reducing idle awake CPU from 6.25% to 5.53% (~0.72 pp) on Elegoo Centauri Carbon 2. It is not sufficient to return to the M8b 0.44% baseline; residual work remains in the general status-update path: Moonraker status updates increment `snapshot.sequence` unconditionally in `src/net/ps_session_merge.c` even when values are unchanged, so `ps_app_model_sync()` / `ps_ui_set_model()` still run per update (with 500 ms idle polling and LVGL ticks). A deeper value-dedup/status-frame gating optimization is deferred beyond M11 (trivial-guard-only scope). **Resolved in M14.5:** LVGL event-mode indev (pauses idle 33 ms read timer) + model fingerprint/diag change gating reduced idle awake CPU to 1.2% on Elegoo Centauri Carbon 2.

## M12 Verification Notes

- Visual/hardware QA on Elegoo Centauri Carbon 2 (armv7 balanced) captured System hub, Display & Theme (top + scrolls), Safety & UI (top + scrolls), Reliability & Recovery, Maintenance, Backup & Restore, Help & Guide, Power modal, and Firmware Restart confirm dialog under `qa/qa/m12/`. Confirmed no leftover tofu glyphs (`•` replacement) or clipped Display title; engine/nav/setting controls render at expected breakpoints.
- Safe live check: injected touch selected Display font `Sans`; debounced config save wrote `font: 1` plus new defaults/maintenance fields, then original config was restored byte-for-byte and service restarted.
- Safety-gated actions intentionally not executed on live hardware: E-STOP trigger modes, firmware restart/recovery, host reboot/shutdown, and printer commands. They are verified by offline tests/static wiring; Reconnect/export/import/reset and acknowledgements remain offline/confirm-gated unless manually invoked.

## M14.5 Verification Notes

- Visual QA on Elegoo Centauri Carbon 2 (armv7 balanced): true Light-mode backgrounds (`#FFFBF7` dark? sampled light; and `#DEE7E6` after seed) with no black root/rail; 7th rainbow pill visibly multi-band in Display & Theme and Wizard Step 4 (raw pixel bands Red/Amber/Green/Cyan/Blue/Violet); HSL custom color modal applied `#B6F051` and persisted `seed_color`; scroll offset preserved after scrolled Font tap (>3 s); rapid taps registered. Evidence under `qa/deploy-m14.5*` (final captures `display-theme-final.png`, `wizard-step4-rainbow-final.png`).
- Connectivity QA: `printers.cfg` CRUD/Add/Edit/Switch/Delete/last-profile guard verified via touch; live Switch kept same PID and Moonraker ready; bounded `wpa_cli` scan returned a local test AP (Connected, 60%, WPA2/WPA3), Connect modal opened with full alphanumeric keyboard and was cancelled without logging credentials; Network Gateway `<gateway-ip>` and live draft IP/Gateway `<centauri-ip>` / `<gateway-ip>`; cached status refresh only on first build/explicit actions.
- Untestable / not executed live: actual WPA passphrase connect and Disconnect (avoid altering Elegoo Centauri Carbon 2 network); physical touch feel assessed via injected touch only; real multi-printer live switch used local Moonraker URL profile rather than a second physical host.

## M15 Verification Notes

- Visual/QA on Elegoo Centauri Carbon 2 (armv7 balanced) captured lock overlay/hold progress/unlock, Rotation/Motion reset-default modal (hold does not select/rotate), AOD overlay/wake, black-sleep wake redraw, persistent offline banner + Reliability tap, and final restored Home under `qa/deploy-m15*/`.
- Pixel checks: AOD background pure black (mean max channel 1.32, no underlying UI bleed); black sleep `FBIOBLANK=4`/backlight 0 with entire framebuffer cleared, wake restores normal Home; offline banner ASCII-only (no tofu); lock hold progress ring and toast verified.
- Safety-gated live triggers intentionally not executed on hardware: E-STOP, Klippy shutdown/runout fault overlay and 100% fault-brightness override are verified offline via UI snapshots/tests and code wiring; physical lock hold feel assessed via injected touch; offline banner verified using local unreachable loopback URL override only.

## M16 Verification Notes

- Gates: clang-format clean, eco + balanced builds clean, `test_ui` render PASS, `scripts/check-ui-refs.py` RESULT 0 failed (all screens <=300 lines, zero raw styles/hex), full CTest 18/18 PASS.
- Visual/QA on Elegoo Centauri Carbon 2 (armv7 balanced) with loopback fake Moonraker (no real printer mutations/network changes): Home overview mode panels, nested folder browser + single-line `Root / calibration` breadcrumbs, Statistics modal, Exclude Object 2D map/confirm, Alerts Acknowledge toast, Spools 13-swatch editor/custom color modal/group cycle/Save, and MMU Path modal all inspected under `qa/deploy-m16/` and `qa/deploy-m16-fix/`.
- Hardware-gated live items not exercised on Elegoo Centauri Carbon 2: active sliced-print object exclusion submission, real Klipper exclude-object execution, and physical Spoolman/MMU hardware; validated via bounded parser tests, async history/object sync tests, host UI snapshots, and loopback mock fixtures.

## M17 Verification Notes

- Gates: clang-format clean, eco + balanced builds clean, `test_ui` render PASS (including full-keyboard typing `BED_` with unchanged input/keyboard Y, reserved autocomplete row, mesh Load/Clear/Probe, 4×4 + empty states, tab persistence), `scripts/check-ui-refs.py` RESULT 0 failed, full CTest 18/18 PASS.
- Visual/QA on Elegoo Centauri Carbon 2 (armv7 balanced) with loopback fake Moonraker (no real printer mutations/network changes): Tune live PA 0.04 / accel 3000 / velocity 300 steppers, PA + tap `Command sent`; Kalico MPC feedforward card `PLA 1.80 / PETG 2.20 / ABS-ASA 2.40`; console full keyboard typing `BED_` suggestion chips `BED_MESH_CALIBRATE/CLEAR/PROFILE` with zero layout shift and tap-to-fill; real 4×4 and varied 9×9 Bed Mesh profile `default`, readable caption, Load/Clear/Probe, Clear keeps Console→Calibrate→Bed Mesh and shows empty state. Evidence `qa/deploy-m17*`.
- Hardware-gated live items not exercised on Elegoo Centauri Carbon 2: actual live Kalico telemetry/mesh submission to printer hardware and MPC feedforward/stepper gcode execution (loopback server accepted scripts read-only only); validated via merge/query parser fixtures, intent/UI tests, and deterministic loopback capture.

## M18 Verification Notes

- Gates: clang-format clean all src/tests/libs/m3e; eco build clean; `test_ui` render PASS incl `m18-calibration`; `scripts/check-ui-refs.py` RESULT 0 failed (screens <=300 lines, zero raw styles/hex); full CTest 21/21 PASS incl new `http_async`, `spools_net`, `updates_net` loopback tests and existing `net_wifi`/`release_pkg`.
- Device QA on Elegoo Centauri Carbon 2 (armv7 balanced): calibration overlay 1/5 and 3/5 target/progress/hint/Cancel screens plus saved toast captured under `qa/deploy-m18/` (`display-calibrate-action.png`, `calibration-overlay.png`, `calibration-progress.png`, `calibration-saved.png`, `final-home-m18.png`); five injected targets persisted `[touch] min_x:0 max_x:532 min_y:0 max_y:300`, then original config restored SHA `8c95c83d…31ca2f`. Fix-cycle sanity/re-capture under `qa/deploy-m18-fix/` (Cancel no config mutation).
- Hardware-gated live items not exercised on Elegoo Centauri Carbon 2: synthetic touch calibration only via injected evdev taps; network hardening (secure RNG, timeout propagation, token CRLF, thumbnail path, result:null) validated offline via loopback/mocks; `release_pkg` verifies armv7/aarch64/mipsel tiers statically.

## M19 Verification Notes

- Gates: clang-format clean all src/tests/libs/m3e; eco configure/build clean (`PS_HAVE_MBEDTLS=0`); `test_ui` render PASS incl `m19-camera`, `m19-dryer`, `m19-dryer-spools`, `m19-usb`, `m19-usb-empty`, `m19-chamber`, `m19-usb-home`; `scripts/check-ui-refs.py` RESULT 0 failed (all screens <=300 lines, zero raw styles/hex/middot); full CTest 21/21 PASS incl AFC-only `SELECT_TOOL`, chamber fixtures, camera/dryer capability detection, HTTPS/WSS tier gating, USB mount/list async sync.
- Device QA on Elegoo Centauri Carbon 2 (armv7 balanced) with loopback fake Moonraker (chamber/webcam/dryer/MMU/AFC lanes + USB file root) and `PICOSCREEN_USB_MOUNT=/media/usb0`: Camera modal/placeholder/frame controls, Chamber Home tile + modal, Dryer modal/started toast, Spools two-row toolbar `S1 (T0)` / `Dryer` / `Path` / `MMU` unclipped and `Drying 55C`, USB banner reserved strip above compact Home quick card with `Move / Home`, `Preheat`, `Camera` all visible, early banner tap opens Print → USB tab/list. Prior banner tap miss was confirmed as 5 s auto-hide timing race, not hit-test; early-tap captures `tap-early2.png`/`tap-early3.png` show USB files. Normal restored Home hidden gated controls (`Chamber`/`USB`/`Camera`/`Dryer`/`Dev`). Evidence `qa/deploy-m19/`, `deploy-m19-fix/`, `deploy-m19-fix2/`.
- Hardware-gated / untestable live on Elegoo Centauri Carbon 2: no chamber heater/thermistor, camera/webcam stream, USB stick mount, filament dryer hardware, MMU/AFC multi-tool lanes, or mbedTLS-capable pro/full runtime target (tier/WSS rejection and guarded TLS source compile-verified; mbedTLS not installed on host). All validated via capability mocks, fixtures, loopback fake server, and host snapshots.
- Cleanup: original config restored SHA-256 `8c95c83df9bed1849d7741ae26234b3c17a868968767d82b391d7c693431ca2f`; fake listener/QA `printers.cfg` removed; stock printer UI stopped, `fb0/blank=0`, backlight 100, 1 thread; Moonraker ready api `[1,5,0]` 27 components Release 26.11.0 Kalico standby.

## M20 Verification Notes

- Full final gate PASS: `clang-format --dry-run --Werror` clean across `src`, `tests`, `libs/m3e`; eco Release build clean; Release full CTest 21/21 PASS; ASan/UBSan Debug build + CTest 21/21 PASS (`ASAN_OPTIONS=detect_leaks=1`, `UBSAN_OPTIONS=print_stacktrace=1`); `PS_UI_RENDER_DIR=qa/uiref test_ui` PASS; `scripts/check-ui-refs.py` RESULT 0 failed. Warning fix: folder-path composition in `src/ui/screens/ps_print_folders.c` (`PS_UI_PATH_MAX + PS_NAME_MAX + 1` buffer + explicit length check/copy) resolved GCC `-Werror=format-truncation`.
- Release matrix: all 15 bundles rebuilt from final HEAD via `scripts/package-releases.sh`; each binary verified static musl, ARM/AArch64/MIPS machine, stripped, zero `DT_NEEDED`/no `INTERP`; `sha256sum -c SHA256SUMS` passed; a second packaging run produced byte-identical archives and identical `SHA256SUMS`.
- Boot persistence on Elegoo Centauri Carbon 2: `/etc/rc5.d/S97picoscreen -> ../init.d/picoscreen` created in persistent `/etc` overlay, ordered after `/etc/rc5.d/S96gui-switcher`; `/etc/init.d/picoscreen` unchanged (`e00c3200…b9c4`, stock-UI stop + `start-stop-daemon`). Current service health verified (PID 22876, threads 1, `fb0/blank=0`, stock printer UI stopped, Moonraker ready); **no actual reboot was performed** during M20 validation.
- Docs/merge: `docs/BENCHMARKS.md` records final M14.5–M19 idle CPU/RSS/PSS plus adaptive-FPS and 0-FPS behavior; `docs/PLAN.md` records final measured status and resolved decisions; `docs/DEPLOY.md` documents the BusyBox runlevel-5 hook. `feat/ui-m3-expressive` fast-forwarded onto local `main`; nothing pushed.

## M21 / v0.0.1 Verification Notes

- Gates after thumbnail OOM fix: `clang-format --dry-run --Werror` clean; balanced Release build clean; Release full CTest **21/21 PASS** including `release_pkg` (400.25 s final rerun); ASan/UBSan Debug build clean and CTest **20/20 PASS** excluding `release_pkg` (`ASAN_OPTIONS=detect_leaks=1`, `UBSAN_OPTIONS=print_stacktrace=1`); `PS_UI_RENDER_DIR=qa/uiref test_ui` PASS; `python3 scripts/check-ui-refs.py` RESULT 0 failed (all rules including `no_raw_style`, `no_hex_literals`, `max_300_lines`, `no_tofu_glyphs`; only U+00B0/U+2022 non-ASCII in screens). New regression `check_thumb_tiles_lvgl_heap` proves 12 cached thumbnails render at both 800x480 (`used=82344`, `max=136632` of `248832` bytes) and 532x300 (`used=82160`, `max=136632` of `248872` bytes); standalone 12/16-thumbnail repro clean under ASan (previously segfault at 12 with `used=246168`). Strict reviewer verdict: **PASS (100%)** after this coverage fix.
- Release matrix: all 15 static musl bundles packaged twice from fixed source; all archives verified with `sha256sum -c`, and the two `SHA256SUMS` files were byte-identical (`sha256 7a836fc0…9453`). QA artifacts: armv7/balanced archive `7c3f8a67…c79`, binary 1,192,704 B SHA-256 `0445abfa13b7ec76a52b414bf90c7d2f8f8ff87aed65378fa32cb16552b6d475`; mipsel/balanced archive `ebe01a6e…7cdf`, binary 1,594,916 B SHA-256 `53c1bdea3f10f3ed21efd16f93745725395943aec05101cb51896117fd6e0dde`. Final docs/commit-inclusive bundles keep both binary hashes while archive manifests update to embed the tagged docs/commit.
- Device QA Elegoo Centauri Carbon 2 (actual Elegoo Centauri Carbon 2, armv7 balanced): print-idle gate (`standby`) and ISA (`armv7l`) verified first; installed binary SHA `0445abfa…d475`; config unchanged SHA `9b70accd443c0de33536aaa5248166e2c780c4492428a8aa879b0423e6fe9289`; `/etc/rc5.d/S97picoscreen` intact; PID 19756, 1 thread; `fb0/blank=0`, backlight 100, Moonraker ready. Settled 10 s telemetry: **0.999% idle CPU** (10 ticks / 10.007 s), **VmRSS 1660 kB**, PSS 1648 kB — both limits passed. Captures `qa/deploy-v001-centauri-carbon-2-fix/`: `01-home-dark.png` (maximized transparent frameless preview), `02-home-light.png`, `03-print-2x2.png`, `04-print-4x2.png`, `05-print-list.png`, `06-file-action-popup.png` (tile tap opens full popup, no crash, PID alive), `meta.json`; all inspected clean.
- Device QA Creality K1 Max (actual Creality K1 Max, mipsel balanced, display_rotate 90): `uname -m mips`; print-idle gate (`standby`) before deploy; installed binary SHA `53c1bdea…0dde`; no permanent boot hooks (`/etc/init.d/picoscreen`, `/etc/rc5.d/S97picoscreen` absent); restored config SHA `9c5cb388d6234340fa7ec0b21e830246db2db83c03ad04f80379c8230fa45362`; stock printer UI restored healthy with original backup hashes intact. Logical 800x480 via raw jzfb 480x800 32bpp stride 1920; backlight 300/300; Moonraker Kalico ready. Tap tile popup opened File Actions without crash (PID alive, no new SIGSEGV) and Cancel/Home returned cleanly. Captures `qa/deploy-v001-k1-max-fix/`: `01-home-max-preview.png`, `02-home-light.png`, `03-print-2x2.png`, `04-print-4x2.png`, `05-print-list.png`, `06-file-action-popup.png`, `07-after-cancel-home.png`, `99-restored-stock-ui.png`, `meta.json`; all inspected clean. Telemetry: with `thumbnails: true` 1 thread, other 800x480 UI alive, idle CPU **1.199%** (12 ticks / 10.011 s), VmRSS 3480 kB / PSS 3476 kB; with `thumbnails: false` CPU **1.799%** (18 ticks / 10.008 s), VmRSS 2620 kB / PSS 2616 kB. K1 Max RSS is dominated by the 1.5 MiB raw framebuffer mapping; the 2.6 MiB threshold is met on the actual Centauri armv7 unit (Elegoo Centauri Carbon 2, 1660 kB) and on K1 Max only with thumbnails disabled (default thumbnail cache costs ~0.86 MiB at 96x96).
- Thumbnail OOM root cause/fix: LVGL built-in heap is 256 KiB (`LV_USE_STDLIB_MALLOC LV_STDLIB_BUILTIN`); `ps_ui_thumb` previously copied every cached 96x96 RGB565A8 tile (27,648 B) into LVGL heap, exhausting it on thumbnail-heavy Print screens and segfaulting during refresh. Per-widget image structs/pixels now use libc `malloc`/`free` (fallback `ps_ui_cube` preserved), and `ps_thumb_cache` stores RGB565+A8 in one `_Static_assert`-sized uint16-aligned `ps_thumb_pixels` union to remove byte-offset subobject UB.
- Not executed live: printing/queuing/deleting/copying files, E-STOP/firmware restart/host reboot/heaters/motion, touch calibration writes, physical multi-tool/chamber/camera/dryer/Spoolman-spool/USB interactions. Verified via offline parser/intent/UI tests and loopback fixtures. Flashforge Creator 5 Pro was never contacted.

## Phase 1 / v0.0.1 Final Pass Verification Notes

- Local gates after final K1 Max ARGB alpha fix: `clang-format --dry-run --Werror` clean; Release eco full CTest **23/23 PASS** including `policy`, `ui`, `ui_soak`, `platform`, and `release_pkg` (528.57 s; `release_pkg` 518.69 s); ASan/UBSan Debug post-fix **22/22 suite PASS plus `release_pkg` 1/1 PASS** (505.33 s; prior pre-alpha full run **23/23 PASS** with leak detection on); `PS_UI_RENDER_DIR=qa/uiref test_ui` PASS; `PS_UI_RENDER_DIR=qa/uiref python3 scripts/check-ui-refs.py` `RESULT: 0 failed` (all rules incl `no_raw_style`, `no_hex_literals`, `max_300_lines`, `no_tofu_glyphs`).
- Release matrix: all 15 static musl bundles (`armv7`/`aarch64`/`mipsel` × `ultra-eco`/`eco`/`balanced`/`pro`/`full`) packaged twice from the final fixed source into `qa/final-rel1` and `final-rel2`; both `SHA256SUMS` byte-identical and every archive contains `LICENSE` + `THIRD_PARTY_LICENSES.md`. Final armv7/balanced archive SHA-256 `c0b8e71bf907fade3b486d0829939f31115661a38ccdf3e230387942101ce021` (631,466 B), binary `3af365839041fdf937c32cdfe106b59c0d785aa30f2b9446eaca84d4eac5ba82` (1,214,648 B); final mipsel/balanced archive `22c79b307388a47790e8d714275a6bc860a05e7b319612a5653db297f5fca884` (712,091 B), binary `0e5e1bc0116314bd70f71f058c54fe1cd9f238360a1af942570c517d2b48cf0e` (1,625,620 B).
- Elegoo Centauri Carbon 2 (armv7l, 532x300): `uname -m` and Moonraker `print_stats.state=standby` gates verified before deploy/restart; deployed final armv7/balanced via guarded upgrade, installed binary SHA matches `3af365…`. Original config SHA `9b70accd443c0de33536aaa5248166e2c780c4492428a8aa879b0423e6fe9289` unchanged; temporary OEM `policy.cfg` (`allow_dev_mode = false`) hid Dev nav and blocked 5-tap About unlock, then removed (Dev present again, no `policy.cfg` remains); `/etc/rc5.d/S97picoscreen` intact; `fb0/blank=0`, backlight 100/100, stock printer UI stopped, Moonraker ready/standby. Final settled 10 s telemetry (PID 30454): **1.499% idle CPU** (15 ticks / 10.010 s), **VmRSS 1104 kB**, PSS 1092 kB, **Private_Dirty 392 kB**, 1 thread. Final captures under `qa/alpha-fix-centauri-carbon-2/` (`00-home-dark.png` with maximized transparent 3D part preview and Dev nav, `01-print-auto.png` Auto-Fit 2x2 smart title `base miffy box` + `GCODE` badges + no Root bar) plus `qa/phase1-centauri-carbon-2/` and `phase1-redeploy-centauri-carbon-2/` (full suite incl Display & Theme `File Browser Layout`, policy hide/unlock checks, Console, Spools, Updates). PicoScreen left running active.
- Creality K1 Max (mips, raw 480x800 rotated 90 via `DISPLAY_ROTATE=3` to 800x480): `uname -m` and idle gates verified; deployed final mipsel/balanced via guarded upgrade with the stock printer UI stopped and no permanent boot hook (`/etc/init.d/picoscreen`, `/etc/rc5.d/S97picoscreen` absent); installed binary SHA matches `0e5e1b…`; original installed config SHA `9c5cb388d6234340fa7ec0b21e830246db2db83c03ad04f80379c8230fa45362` unchanged; active process uses separate mode-600 QA config SHA `5e9edef2…862ca` with `display_rotate: 90`, URL the local Moonraker endpoint. Live Moonraker ready (`api 1.5.0`, `klippy_state=ready`, `print_stats.state=standby`, webcam component present; chamber ~23.7 C, MCU ~31.7 C). Final settled 10 s telemetry (PID 12641): **0.599% idle CPU** (6 ticks / 10.009 s), **VmRSS 2268 kB (2.215 MiB)**, PSS 2264 kB, **Private_Dirty 752 kB**, 1 thread; `fb0/blank` sysfs reads 0 bytes on this kernel, backlight 300/300 with `bl_power=0`, live captures confirm display active/unblanked. Captures under `qa/alpha-fix-k1-max/` (Home dark with Chamber `23°` tile/MCU `31°`–`32°` chip/Camera active/maximized transparent preview, Print Auto-Fit 3x2 smart titles + `GCODE` badges/no Root bar, Console dark showing fixed `No console output yet.` with live chip, final Home dark) plus `qa/phase1-k1-max/` and `phase1-redeploy-k1-max/` (full suite incl File Actions popup, System, Display & Theme `File Browser Layout`, Spools, Updates). PicoScreen left running active with the stock printer UI stopped.
- Physical K1 Max black-panel root cause + built-in fix: Creality K1 Max jzfb framebuffer is ARGB32 `rgba 8/16,8/8,8/0,8/24` (alpha byte offset 24). PicoScreen wrote alpha `0x00`, making the hardware layer fully transparent while raw RGB captures still showed the UI (`alpha0=384000`, `alphaFF=0`). `ps_fbdev` now parses the framebuffer transparent descriptor, computes a safe opaque-alpha mask, clears 32bpp alpha surfaces to opaque black, and ORs opaque alpha bits into every 32bpp present path (rotated and pwrite/mmap); `ps_backlight_open` also best-effort sets sibling `bl_power=0` to recover panels left powered down. Regression `test_fbdev_argb32_alpha` covers opaque ARGB present, clear, mask, and rotated present. Post-fix raw `/dev/fb0` readback on Creality K1 Max confirms **`alpha0=0`, `alphaFF=384000`, `other=0`** after Home, Print, Console, and final Home; captures clean with no stale frames.
- Bug-hunt cycle 1: Console sweep on Creality K1 Max found a live connection with zero Moonraker `gcode_store` output showed `Waiting for Moonraker...`; fixed `fill_log` to show `No console output yet.` when `link_state == PS_LINK_LIVE` (and added regression in `tests/test_ui_soak.c`). Rebuilt/redeployed both printers and re-captured Elegoo Centauri Carbon 2/Creality K1 Max; Creality K1 Max Console dark/light verified showing `No console output yet.` with live chip. No other real defects observed; Flashforge Creator 5 Pro never contacted.
- Licensing/privacy cleanup: `LICENSE`, `README.md`, `CONTRIBUTING.md`, `THIRD_PARTY_LICENSES.md`, `docs/OEM_GUIDE.md` state paid written commercial license from MrScarl3t for OEMs/hardware manufacturers/commercial distributors before pre-install/commercial distribution, free unmodified official-release use for end users/non-commercial custom ROMs, and contributor fork/PR terms under `CONTRIBUTING.md`; public identity is MrScarl3t only. Internal agent configuration files are ignored and untracked; public tracked files scanned clean for private LAN IPs, AI tool names, legal names, secrets/tokens/API keys, and private keys.

## Untestable on Supported Hardware (Elegoo Centauri Carbon 2 / Creality K1 Max)

| Feature | Milestone(s) | Why untestable | Test path |
| --- | --- | --- | --- |
| MMU / AFC | M16.6, M19.2 | Both supported machines are single-extruder 1T; `PS_CAP_MMU` / `PS_CAP_AFC` absent. | Offline loopback mocks and host UI snapshots; verify capability gating. |
| Chamber | M19.1 | No chamber heater/thermistor capability exposed on Elegoo Centauri Carbon 2 or Creality K1 Max. | Unit tests with capability-enabled fixtures; host simulator. |
| Spoolman spools | M16.6 | No Spoolman spools configured on either printer during QA. | Mock `/server/spoolman/spool` fixtures and offline UI tests. |
| USB drive | M19.4 | No USB stick/mount exposed during either QA run. | Host tests + simulator with mocked mount/events. |
| Webcam | M19.3 | No live camera stream configured/exercised on Elegoo Centauri Carbon 2 or Creality K1 Max. | Capability-gated mock tests and host snapshots. |
| Multi-tool | M19.2 | Both supported machines are single-tool (`1T`); no `T1`–`T9` hardware. | Capability/mock tests for tool selection and UI states. |

## Final Resolution / Device Profile / Browser & OEM Pass (2026-12-17)

- **Resolution + physical-screen (`dp`) scaling:** `[display] screen_diagonal_in`
  persists `0` (auto) or `3.5`/`4.3`/`5.0`/`7.0`; `ps_metrics` derives PPI from
  resolution + diagonal (baseline `174.5 PPI` at 532x300/3.5", ~`218 PPI` at
  800x480/4.3") and clamps the UI scale to `85–130%` (100% on Elegoo Centauri Carbon 2, ~125% on
  Creality K1 Max). `m3e_tokens` rescales typography, padding, gaps, icons, radii and
  control heights so physical touch targets stay ~9–10 mm and cards fill the
  panel evenly. `Screen Size` is exposed in Setup Wizard Step 2 and
  `System → Display & Theme`; existing configs remain compatible.
- **Persistent hardware profile:** `/etc/picoscreen/device.cfg` stores
  `board_id`, framebuffer path/native dimensions/rotation/diagonal,
  `present_mode` (`pwrite`/`mmap`), touch evdev path and backlight path, seeded
  from `config/devices/centauri-carbon-2.cfg` or `k1-max.cfg` on fresh installs
  and updated atomically from detected runtime values. Installer auto-seed
  falls back through env override, device-tree model, framebuffer
  `virtual_size` and `uname -m` so a K1 Max seeds `k1-max` without an override
  (verified on Creality K1 Max with a fresh temp prefix: `board_id: k1-max`,
  `display_rotate: 90`). Cached printer capability flags (`firmware`,
  `kinematics`, `job_queue`, `spoolman`, `update_manager`, `chamber`, `webcam`,
  `extruder_mpc`, `bed_mpc`) persist per printer profile in `printers.cfg` for
  instant capability-gated UI before live Moonraker refresh. `PS_OEM_LOCK_DEV`
  is wired in CMake (default OFF) and `policy.cfg`
  `allow_theme_edit`/`lock_settings` checks are enforced in
  `ps_system_display.c`.
- **Smart File Browser + badges:** Single-row Print header
  `Files | Queue & History` + single-line `Sort ▾` + `Search` (no wrapping at
  532x300 or 800x480), `Auto-Fit` grid default with `Display & Theme → File
  Browser Layout` (`Auto | List | 2x2 | 4x2`), hidden top-level `Root`
  breadcrumb, smart-shortened tiles (`base miffy box`), and M3 file-type
  overlays (`GCODE`, `3MF`, `TXT`, `N/A`) over transparent 3D parts. Home
  `ALERTS` values (`OK` / `No alerts`) are centered and stacked consistently,
  and Quick Card buttons keep balanced proportions at both scale factors.
- **Dual-printer bug-hunt (2 cycles + final reviewer badge fix, stopped at 0
  new REAL defects):** cycle 1
  on Elegoo Centauri Carbon 2/Creality K1 Max found two real Creality K1 Max visual/functional defects: Software
  Updates action buttons clipped/wrapped at ~125% scale (`Update All`,
  `Update`), and a web-interface component was falsely marked update-available when installed
  `v1.38.1` only differed by a leading `v` from remote `1.38.1`. Fixed with
  measured scaled button widths/heights in `ps_system_updates.c` /
  `ps_system_updates_rows.c` plus a 125% geometry regression in `tests/test_ui.c`,
  and optional leading `v`/`V` normalization in `ps_updates_net.c` plus
  `test_version_prefix_normalization`. Cycle 2 on fixed candidate2 verified
  both fixes live (Updates all “Up to date”, single-line buttons, web interface
  `v1.38.1` up to date), captured and inspected the full Home/Print/File
  Action/Spools/Console/Display & Theme/Updates/policy sets on both printers,
  and found no new real visual or functional defects. The strict reviewer gate
  then caught one remaining contract defect: unknown file-type badge rendered
  `?` instead of the required `N/A`; fixed in `ps_print_titles.c` +
  contracts/`test_ui.c`, re-ran all gates, and deployed candidate3 to both
  printers for final captures/telemetry. Camera modal remains the known M19.3
  honest placeholder (`No live stream configured`, no live stream endpoint
  configured/exercised; local `/webcam/?action=snapshot` returned 404) and is
  documented as an untestable/unimplemented live-stream limitation, not a new
  defect.
- **All gates PASS after final fixes:** clang-format dry-run clean; Release eco
  CTest **24/24 PASS** including `release_pkg` (2026-12-17 final-tree gate);
  ASan/UBSan Debug
  CTest **23/23 PASS** excluding `release_pkg` with leak detection
  (`ASAN_OPTIONS=detect_leaks=1`, `UBSAN_OPTIONS=print_stacktrace=1`);
  `test_ui` render PASS at 532x300 and 800x480; `scripts/check-ui-refs.py`
  `RESULT: 0 failed` (including no raw styles, no hex literals, 300-line cap,
  no tofu glyphs). Reconnect/backoff coverage passed incl `test_ws`,
  `test_ws_backoff`, and `ctest -R 'updates_net|ws_backoff|moonraker' -> 3/3`.
- **Dual-printer final QA (candidate3, awake Home, 10 s window, `CLK_TCK=100`):**
  - Elegoo Centauri Carbon 2 (armv7/balanced, 532x300, 3.5"): binary 1,261,788 B SHA
    `e4c00ba972dd9850c435485ad2a15e2ddde6f624cc48b9bb29e8ee8215256ccd`,
    tar SHA `07ffb6a72ea92b71a8ba5c7b1030bffba18d572fcd8379b897fce3d52812150b`;
    original config SHA
    `9b70accd443c0de33536aaa5248166e2c780c4492428a8aa879b0423e6fe9289`
    preserved, `device.cfg` SHA `f086b0fd...b596179f87`
    (centauri-carbon-2, 532x300, rotate 0, 3.5", pwrite), layout SHA
    `5ed7f7c9...d8b9c8`. Final PID 20203: 60 s soak VmRSS **1024 -> 1176 kB**
    (settled 924 -> 868 kB), PSS 1012 -> 1164 kB, Private_Dirty 356 -> 432 kB;
    settled idle CPU **0.800%** (10 s; 60 s avg 0.917%; post-restart transient
    1.799%); 1 thread, 9 FDs; `fb0/blank=0`, backlight 100/100;
    `/etc/rc5.d/S97picoscreen` intact. Temporary `policy.cfg`
    (`allow_dev_mode = false`) hid Dev nav and blocked 5-tap About unlock
    (cycle 1 proof); then removed and original config restored exact, policy
    absent.
  - Creality K1 Max (mipsel/balanced, 480x800 raw / 800x480 logical rotate 90, 4.3"):
    binary 1,696,996 B SHA
    `daa8f53578ffd491e8d29ae3a14eb1ebb3594ba010c9a27317afe90a200c6790`,
    tar SHA `b6917378ad2a8646e36c16da6ff01c24fd81aff95f757fb83ee5c2e3605df94d`;
    original config SHA
    `9c5cb388d6234340fa7ec0b21e830246db2db83c03ad04f80379c8230fa45362`
    preserved, `qa-final.cfg` SHA `654d6a56...7da256a`, `device.cfg` SHA
    `b18772a15b9d057245e16abb7e5cf67ed54716be4bad425236482daf096b1bee`
    (k1-max, 480x800 native, rotate 90, 4.3", mmap), layout SHA
    `5ed7f7c9...d8b9c8`. Final PID 14800: 60 s soak VmRSS **2188 kB stable**,
    PSS 2184 kB, Private_Dirty **736 kB** (<1024); settled idle CPU **1.199%**
    (10 s; 60 s avg 1.449%; post-restart transient 2.198%); 1 thread, 9 FDs;
    backlight 300/300, no AOD during soak; no permanent `/etc/init.d` or
    `/etc/rc5.d` hook, stock printer UI stopped. Live Kalico chamber/MCU data:
    `chamber_temp=21.98°C`, `mcu_temp=30.52°C`, `nozzle_mcu_temp=42.14°C`,
    `chamber_fan` target 35°C power 0; Home shows Chm 22°, MCU 30°, Toolhead
    29°, Bed 24°, Chamber 22°, Host `--`; camera modal opens
    controls/capture/timelapse with honest no-live-stream text and reset frames.
  - Both printers left with PicoScreen running active awake Home; print state
    standby; no heaters, motion, E-STOP, or host reboot triggered. Flashforge Creator 5 Pro was
    never contacted. Final captures under
    `qa/dp-q3-20261217/`: `145_home_dark.png`,
    `145_home_light.png`, `145_home_final_awake.png`, `145_print_autofit.png`,
    `145_file_action_popup.png`, `145_spools.png`,
    `145_console_{terminal,tune,calibrate,macros}.png`, `145_system.png`,
    `145_display_theme_{top,layout,light}.png`, `145_updates.png`;
    `141_home_dark.png`, `141_home_light.png`, `141_home_final_awake.png`,
    `141_print_autofit.png`, `141_file_action_popup.png`, `141_spools.png`,
    `141_console_{terminal,tune,calibrate,macros}.png`, `141_system.png`,
    `141_display_theme_{layout,light}.png`, `141_updates.png`,
    `141_camera.png`, plus `REPORT.md`, deployment/restart logs, and
    telemetry/final status files. Policy proof remains under
    `qa/dp-q1-20261217/`. All inspected clean: single-row
    sort/search header, Auto-Fit grids, smart shortened names, transparent 3D
    parts/badges, hidden Root bar, centered ALERTS, no button wrap/clip, and
    both Screen Size + File Browser Layout rows visible.
- **Final release packaging gate:** `scripts/package-releases.sh` validates
  `PS_PKG_BUILD_ROOT` stays outside the repository and clears each
  `$BUILD_ROOT/pkg-<isa>-<tier>` directory before configure/build so stale
  objects can never enter a bundle. All 15 static musl bundles
  (`armv7`/`aarch64`/`mipsel` × `ultra-eco`/`eco`/`balanced`/`pro`/`full`)
  were rebuilt twice with fresh independent build/release roots and produced
  byte-identical `SHA256SUMS`, with `LICENSE`, `THIRD_PARTY_LICENSES.md`,
  release docs and device profiles in every archive.
- File-type badge evidence: `ps_print_titles.c`/`ps_print_badge.c` map unknown
  extensions to the `N/A` badge alongside `GCODE`, `3MF` and `TXT`
  (`tests/test_ui.c` asserts the `N/A` label, error-container color class and
  label fit). Live QA libraries exposed only `.gcode` files, so no
  unknown-extension badge appeared on device; the headless RGB565 `test_ui`
  render is the sole visual evidence for the `N/A` string.
- Public identity is `MrScarl3t` only; tracked files contain no private legal
  name, AI/tool names, temporary agent-output paths, printer API keys, tokens,
  credentials, or private keys.

## Wave 4 Verification Notes

- Offline CTest passed Balanced Release 41/41 in 65.12 s,
  Balanced Debug ASan/UBSan 41/41 in 76.06 s, OEM-locked Balanced
  Release 41/41 in 62.64 s (including UI and soak), and Eco
  Release 42/42 in 1413.49 s (including `release_pkg`).
- Clang-format and source policy passed. All 275 production C files and
  all test C files are at most 300 lines. All 171 public header contracts
  passed and the banned function scan found 0 hits. The UI test runner is
  141 lines and the split retained all 406 original `PS_CHECK` assertions.
- UI rendering passed and the reference checker reported `RESULT: 0 failed`.
  Mutual C-file call pairs fell from 22 to 0 in production and 31 to 0 in tests.
- ARMv7 Release produced stripped static hard-float binaries for both tiers.
  Compared with `fde3539`, the file sizes were as follows.
  Eco 1,322,304 → 1,280,400 bytes (-41,904).
  Balanced 1,407,504 → 1,361,360 bytes (-46,144).
- Verification ran offline. Printer access and deployment were deferred.
