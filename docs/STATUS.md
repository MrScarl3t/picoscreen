# PicoScreen Status

Updated: 2026-12-14
Branch: `feat/ui-m3-expressive`
Source of truth: `master.md`

## Milestones

| Milestone | Status | Verified on `.145` | Notes |
| --- | --- | --- | --- |
| M0–M8b | Done | Yes | Toolchain, core/net/config/platform baseline, 15 static musl bundles, `.145` qualification (Kalico/Cosmos, `PS_MAX_OBJECTS=192`, `FBIOBLANK` unblank, `dim_level: 40`, RSS 2.5 MiB) and UI alignment passes 1–3. |
| M9 | Done | Yes | Critical on-device bugfixes (`P0` LIVE): system subpages full-height/scroll, MCU+Host home graph series (incl. Kalico `temperature_host mainboard`) and sync Y-axis, spool Swap/atomic active_id, shared preheat presets, fans bounds guard, core/app hygiene. armv7 balanced; RSS 2.2 MiB, CPU ~6.6%. |
| M10 | Done | Yes | Adaptive 33 ms active / 500 ms idle ticks, 0-FPS dark sleep with paused LVGL + graph timers, async console/kinematics seeding, M3 Expressive auto-dismiss command toast with duplicate-toast fix. armv7 balanced; RSS 2.3 MiB, idle CPU 6.25%, blanked 0.93%. |
| M11 | Queued | Next | Config persistence and live hardware settings (`P0` LIVE). |
| M12 | Queued | No | Full System subpages and navigation parity (`P1` LIVE). |
| M13 | Queued | No | First-boot setup wizard (`P1` LIVE). |
| M14 | Queued | No | Hidden developer mode and resource optimizer (`P1` LIVE). |
| M15 | Queued | No | Global overlays and safety UX (`P1` LIVE). |
| M16 | Queued | No | Home, Spools, Print functional parity (`P1` LIVE/HOST). |
| M17 | Queued | No | Console, Tune, Calibrate deep parity (`P1` LIVE). |
| M18 | Queued | No | Network, security, platform hardening (`P2` LIVE/HOST). |
| M19 | Queued | No | Hardware-blocked / optional integrations (`P3` HOST/Future Hardware). |
| M20 | Queued | No | Final release matrix, reboot persistence, local merge (`P1` LIVE). |

## Untestable on .145 Hardware

| Feature | Milestone(s) | Why untestable on `.145` | Test path |
| --- | --- | --- | --- |
| MMU / AFC | M16.6, M19.2 | `.145` is a 1T direct-drive machine; `PS_CAP_MMU` / `PS_CAP_AFC` absent. | Offline loopback mocks and host UI snapshots; verify capability gating. |
| Chamber | M19.1 | `PS_CAP_CHAMBER = 0`; no chamber heater/thermistor on `.145`. | Unit tests with capability-enabled fixtures; host simulator. |
| Spoolman spools | M16.6 | No Spoolman spools configured on `.145`. | Mock `/server/spoolman/spool` fixtures and offline UI tests. |
| USB drive | M19.4 | Requires BusyBox mount watcher and a USB stick not present on `.145`. | Host tests + simulator with mocked mount/events. |
| Webcam | M19.3 | `PS_CAP_CAMERA = 0`; no camera configured on `.145`. | Capability-gated mock tests and host snapshots. |
| Multi-tool | M19.2 | `.145` is single-tool (`1T`); no `T1`–`T9` hardware. | Capability/mock tests for tool selection and UI states. |
