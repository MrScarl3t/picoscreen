# PicoScreen Status

Updated: 2026-12-15
Branch: `feat/ui-m3-expressive`
Source of truth: `master.md`

## Milestones

| Milestone | Status | Verified on `.145` | Notes |
| --- | --- | --- | --- |
| M0–M8b | Done | Yes | Toolchain, core/net/config/platform baseline, 15 static musl bundles, `.145` qualification (Kalico/Cosmos, `PS_MAX_OBJECTS=192`, `FBIOBLANK` unblank, `dim_level: 40`, RSS 2.5 MiB) and UI alignment passes 1–3. |
| M9 | Done | Yes | Critical on-device bugfixes (`P0` LIVE): system subpages full-height/scroll, MCU+Host home graph series (incl. Kalico `temperature_host mainboard`) and sync Y-axis, spool Swap/atomic active_id, shared preheat presets, fans bounds guard, core/app hygiene. armv7 balanced; RSS 2.2 MiB, CPU ~6.6%. |
| M10 | Done | Yes | Adaptive 33 ms active / 500 ms idle ticks, 0-FPS dark sleep with paused LVGL + graph timers, async console/kinematics seeding, M3 Expressive auto-dismiss command toast with duplicate-toast fix. armv7 balanced; RSS 2.3 MiB, idle CPU 6.25%, blanked 0.93%. |
| M11 | Done | Yes | Config round-trip fixes (`job_queue` module alias under `[features]`/`[modules]`, validation message, seed example), atomic debounced `ps_cfg_save()` (temp+fsync+rename), live backlight/rotation/auto-sleep/motion controls verified via injected touch on `.145`; armv7 balanced; RSS 2.3 MiB (VmRSS 2344 kB / PSS 2332 kB), idle awake CPU 5.53% (from 6.25%). Graph skip-unchanged guard applied; see residual CPU note below. |
| M12 | Done | Yes | Full System hub parity: Display & Theme (6 seeds, font, motion speed, always-on/sleep/ambient controls), Safety & UI (real E-Stop mode, touch lock, fault attention, log/language, wizard hook, reliability link), nested Reliability & Recovery / Maintenance / Backup & Restore / Help & Guide pages, canonical 100-event ring, and Power modal unify + Firmware Restart confirmation. armv7 balanced; VmRSS 2376 kB / PSS 2364 kB, idle awake CPU 5.38%; config font persistence verified via touch and restored. |
| M13 | Done | Yes | First-boot 5-step wizard on `lv_layer_top`: Welcome with 17-greeting ticker + EN/NL/DE/FR/ES, orientation cards with phone glyphs/live rotation, Network & Moonraker summary, Night/Day theme + 6 M3 seed swatches live retheme, Typography + detected summary (`Kalico • CoreXY • 1T • Moonraker :80`) + Finish & Save toast; `first_run_complete` persisted in `[ui]`, auto-open on false, relaunch from Safety & UI. Device captures under `/tmp/opencode/deploy-m13/m13-fix2-*`. armv7 balanced binary SHA-256 `3ac5b678…f2c45`; VmRSS 2380 kB / PSS 2368 kB, CPU 5.00%, 1 thread. |
| M14 | Done | Yes | Hidden Dev mode: About version button 5-tap unlock within 2 s with HTML toast countdown, amber `Dev` nav item with code-brackets icon (`ps_shell.c` hide/role), red `Disable Dev Mode`; `ps_dev.c` + `ps_dev_cards.c` (<=300 lines, 0 raw styles/hex) with Eco/Balanced/Full profile selector updating feature toggles, 11 qualitative CPU/RAM impact cards, live `picoscreen.cfg` preview via provider + Export CFG, real RSS/PSS/CPU from `ps_diag` (now all tiers); fixed model-sync active-screen reflow resetting scroll. armv7 balanced binary SHA-256 `e2e467a9…23eb2`; VmRSS 1932 kB / PSS 1920 kB, CPU 5.18% baseline, 1 thread. Reviewer PASS (100%). |
| M14.5 | Done | Yes | UX/Input/Theme/Connectivity pass: touch scroll_limit 24/tuned throw, event-mode indev + 16 ms drain/immediate timer, model fingerprint & diag change gating (idle CPU 5.18% → 1.2%); shared fill-style light surfaces + full retheme refresh; recursive scroll preservation across same-screen rebuilds; 7th rainbow seed pill in Display & Theme + Wizard Step 4 with compact HSL custom color modal (retheme + persist `seed_color`, pixel-verified bands); `printers.cfg` atomic max-8 store seeded from `moonraker_url` with Printers list/Active badge/Add/Edit/Delete/last guard + live WS Switch; bounded no-shell `wpa_cli`/`ip` WiFi backend split cmd/parse/cache with cached non-forking status, live scan (SSID/signal/security/Connected), Connect modal full alphanumeric keyboard + Disconnect, DHCP/Static IP/Gateway + DNS config, unavailable notices; docs ARCHITECTURE/M3E_CATALOG/WIDGET_GUIDE updated. Captures `/tmp/opencode/deploy-m14.5-final/display-theme-final.png` & `wizard-step4-rainbow-final.png` plus prior QA dirs `/tmp/opencode/deploy-m14.5/`, `-fix/`, `-fix2/`, `-fix3/`. armv7 balanced archive SHA-256 `79dbc53b…1f05fad`, binary SHA-256 `afa6865a…4eea3af`; config restored SHA `8c95c83d…31ca2f`; VmRSS 1888 kB / PSS 1876 kB, idle CPU 1.2% (6 ticks/5 s), 1 thread; CTest 18/18 incl `test_net_wifi` + rainbow pixel checks; reviewer PASS (100%). |
| M15 | Done | Yes | Global overlays and safety UX: local hold-to-unlock lock overlay with 2/3s ring/hold timer and toast; black 0-FPS FBIOBLANK sleep with framebuffer clear/wake redraw and swallowed wake tap; opaque AOD overlay (clock/status/ETA/progress/Tool+Bed temps/60s anti-burn-in shift); persistent top offline/Klippy-shutdown banner (tap opens Reliability & Recovery); full-screen fault attention overlay on E-STOP/firmware shutdown/runout with 100% brightness override and tap ack; 450 ms hold-to-wobble reset modal (`Reset to default?`) wired to Display & Safety setting segments with click suppression; klippy state sync + cfg reset provider. Captures under `/tmp/opencode/deploy-m15/`, `/tmp/opencode/deploy-m15-fix/`, `/tmp/opencode/deploy-m15-fix2/`. armv7 balanced binary SHA-256 `5cff1d7c…53c8`; VmRSS 1944 kB / PSS 1932 kB, idle CPU 1.60%, 1 thread; CTest 18/18. Reviewer PASS (100%). |
| M16 | Queued | No | Home, Spools, Print functional parity (`P1` LIVE/HOST). |
| M17 | Queued | No | Console, Tune, Calibrate deep parity (`P1` LIVE). |
| M18 | Queued | No | Network, security, platform hardening (`P2` LIVE/HOST). |
| M19 | Queued | No | Hardware-blocked / optional integrations (`P3` HOST/Future Hardware). |
| M20 | Queued | No | Final release matrix, reboot persistence, local merge (`P1` LIVE). |

## M11 Idle CPU Residual Note

The trivial skip-unchanged guard in `src/ui/screens/ps_home_graph.c` stops flat temperature samples from pushing into `m3e_graph_push_series()` (no chart invalidation/flush), reducing idle awake CPU from 6.25% to 5.53% (~0.72 pp) on `.145`. It is not sufficient to return to the M8b 0.44% baseline; residual work remains in the general status-update path: Moonraker status updates increment `snapshot.sequence` unconditionally in `src/net/ps_session_merge.c` even when values are unchanged, so `ps_app_model_sync()` / `ps_ui_set_model()` still run per update (with 500 ms idle polling and LVGL ticks). A deeper value-dedup/status-frame gating optimization is deferred beyond M11 (trivial-guard-only scope). **Resolved in M14.5:** LVGL event-mode indev (pauses idle 33 ms read timer) + model fingerprint/diag change gating reduced idle awake CPU to 1.2% on `.145`.

## M12 Verification Notes

- Visual/hardware QA on `.145` (armv7 balanced) captured System hub, Display & Theme (top + scrolls), Safety & UI (top + scrolls), Reliability & Recovery, Maintenance, Backup & Restore, Help & Guide, Power modal, and Firmware Restart confirm dialog under `/tmp/opencode/qa/m12/`. Confirmed no leftover tofu glyphs (`•` replacement) or clipped Display title; engine/nav/setting controls render at expected breakpoints.
- Safe live check: injected touch selected Display font `Sans`; debounced config save wrote `font: 1` plus new defaults/maintenance fields, then original config was restored byte-for-byte and service restarted.
- Safety-gated actions intentionally not executed on live hardware: E-STOP trigger modes, firmware restart/recovery, host reboot/shutdown, and printer commands. They are verified by offline tests/static wiring; Reconnect/export/import/reset and acknowledgements remain offline/confirm-gated unless manually invoked.

## M14.5 Verification Notes

- Visual QA on `.145` (armv7 balanced): true Light-mode backgrounds (`#FFFBF7` dark? sampled light; and `#DEE7E6` after seed) with no black root/rail; 7th rainbow pill visibly multi-band in Display & Theme and Wizard Step 4 (raw pixel bands Red/Amber/Green/Cyan/Blue/Violet); HSL custom color modal applied `#B6F051` and persisted `seed_color`; scroll offset preserved after scrolled Font tap (>3 s); rapid taps registered. Evidence under `/tmp/opencode/deploy-m14.5*` (final captures `display-theme-final.png`, `wizard-step4-rainbow-final.png`).
- Connectivity QA: `printers.cfg` CRUD/Add/Edit/Switch/Delete/last-profile guard verified via touch; live Switch kept same PID and Moonraker ready; bounded `wpa_cli` scan returned real `Linksys00284` AP (Connected, 60%, WPA2/WPA3), Connect modal opened with full alphanumeric keyboard and was cancelled without logging credentials; Network Gateway `192.168.178.1` and live draft IP/Gateway `192.168.178.145` / `192.168.178.1`; cached status refresh only on first build/explicit actions.
- Untestable / not executed live: actual WPA passphrase connect and Disconnect (avoid altering `.145` network); physical touch feel assessed via injected touch only; real multi-printer live switch used local Moonraker URL profile rather than a second physical host.

## M15 Verification Notes

- Visual/QA on `.145` (armv7 balanced) captured lock overlay/hold progress/unlock, Rotation/Motion reset-default modal (hold does not select/rotate), AOD overlay/wake, black-sleep wake redraw, persistent offline banner + Reliability tap, and final restored Home under `/tmp/opencode/deploy-m15*/`.
- Pixel checks: AOD background pure black (mean max channel 1.32, no underlying UI bleed); black sleep `FBIOBLANK=4`/backlight 0 with entire framebuffer cleared, wake restores normal Home; offline banner ASCII-only (no tofu); lock hold progress ring and toast verified.
- Safety-gated live triggers intentionally not executed on hardware: E-STOP, Klippy shutdown/runout fault overlay and 100% fault-brightness override are verified offline via UI snapshots/tests and code wiring; physical lock hold feel assessed via injected touch; offline banner verified using local unreachable loopback URL override only.

## Untestable on .145 Hardware

| Feature | Milestone(s) | Why untestable on `.145` | Test path |
| --- | --- | --- | --- |
| MMU / AFC | M16.6, M19.2 | `.145` is a 1T direct-drive machine; `PS_CAP_MMU` / `PS_CAP_AFC` absent. | Offline loopback mocks and host UI snapshots; verify capability gating. |
| Chamber | M19.1 | `PS_CAP_CHAMBER = 0`; no chamber heater/thermistor on `.145`. | Unit tests with capability-enabled fixtures; host simulator. |
| Spoolman spools | M16.6 | No Spoolman spools configured on `.145`. | Mock `/server/spoolman/spool` fixtures and offline UI tests. |
| USB drive | M19.4 | Requires BusyBox mount watcher and a USB stick not present on `.145`. | Host tests + simulator with mocked mount/events. |
| Webcam | M19.3 | `PS_CAP_CAMERA = 0`; no camera configured on `.145`. | Capability-gated mock tests and host snapshots. |
| Multi-tool | M19.2 | `.145` is single-tool (`1T`); no `T1`–`T9` hardware. | Capability/mock tests for tool selection and UI states. |
