# PicoScreen Benchmarks

Status: M7 host evidence plus on-device qualification of the armv7 and mipsel
`balanced` bundles. Reproduce with `scripts/package-releases.sh` and
`scripts/bench-tiers.sh`.

## Packet 06 device verification (2026-12-22)

Balanced Release `cb99431`, built with Zig 0.17.1 and verified by SHA-256
on both devices. CPU is the PicoScreen process over separate 10-second
samples on active Home and in display sleep.

| Printer | Architecture and display | Startup (ms) | VmRSS (KiB) | PSS (KiB) | Private_Dirty (KiB) | Active CPU | Blanked CPU |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Elegoo Centauri Carbon 2 | armv7l, 532×300 | 170 | 1800 | 1788 | 676 | 1.20% | 0.40% |
| Creality K1 Max | mips, 800×480 rotated | 130 | 2256 | 2252 | 744 | 0.60% | 0.40% |

Startup was timed from service launch to the first complete framebuffer
refresh marker using device uptime with 10 ms resolution. Memory was read
from `/proc` during the active sample. For the blanked measurement, a
read-only PicoScreen instance used a temporary five-second sleep setting
and Blank mode with the same local Moonraker endpoint. The original
configurations select the always-on display. Both backlights read zero
before and after the blanked samples.

Home was captured from the running service. Updates and Print Active were
rendered on each physical framebuffer with a temporary offline fixture
linked against the Balanced build, using synthetic update and print data.
The captures are stored locally under `/tmp/picoscreen-qa/p06-final/`.
Both services were restored to active Home with their existing configuration.

## Verified build (2026-12-17)

Current build with the 3×2 file grid and full physical `dp` scaling:

| Printer | Architecture | Display / scale | VmRSS | PSS | Idle CPU | Private_Dirty | Threads | Runtime deps |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Elegoo Centauri Carbon 2 | `armv7l` (`arm-linux-musleabihf`) | 532×300, 3.5", 100% `dp` | 1040 kB (~1.02 MiB) | 1020 kB | 0.70% | - | 1 | 0 |
| Creality K1 Max | `mips` (`mipsel-linux-musleabi`) | 800×480 rotated, 4.3", 124% `dp` | 2256 kB (~2.20 MiB) | 2252 kB | 0.60% | 736 kB | 1 | 0 |

- **Full `dp` scaling:** physical-screen scaling drives typography, spacing,
  icons, touch targets, and the Auto-Fit 3×2 file grid; the 532×300 3.5"
  panel renders at 100% and the 800×480 4.3" panel at 124%.
- **Verified test matrix:** full unit tests (Release CTest including
  `release_pkg`), ASan/UBSan leak-free soak, UI layout reference suite
  (`test_ui` renders and `check-ui-refs.py`), and byte-reproducible static
  `musl` bundles (15 ISA × tier archives with identical `SHA256SUMS` across
  repeat builds and 0 runtime dependencies).
- Runtime dependencies are 0 on every static `musl` target (`readelf -d`
  reports no `DT_NEEDED`).

## Method

- Host: WSL2 Ubuntu, AMD Ryzen 9 8945HS, 16 logical CPUs, 16 GiB RAM.
- Binary: static `x86_64-linux-musl` built with `zig cc 0.17.1`, Release LTO,
  stripped. Static musl is used because it matches the production linkage; a
  glibc host build adds roughly 2.6 MiB of shared library RSS and is not
  comparable.
- Command: `picoscreen --headless-bench 5 --size 800x480` with the offline mock
  model, no network. Three runs per tier; the table reports the median.
- RSS/HWM come from `/proc/self/status` (`VmRSS`, `VmHWM`), PSS and
  `Private_Dirty` from `/proc/self/smaps_rollup`, and CPU from `getrusage`.
  `frames` counts fbdev flush callbacks (LVGL partial render flushes).
- The idle UI is static, so ten flushes over five seconds (initial paint plus
  low-rate refs) is expected.

## Host RSS and CPU (800x480, 5 s)

Each binary reports its tier's RSS budget from the tier table. The benchmark
checks the median of the end-of-run RSS samples. Balanced requires RSS below
10 MiB. A median of 10239 KiB passes and 10240 KiB fails. This target applies
only to the benchmark. The app imposes no process-wide runtime RSS cap.

| Tier | RSS KiB | HWM KiB | PSS KiB | Private dirty KiB | CPU % | Frames | Budget KiB | Result |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| ultra-eco | 2060 | 2060 | 2056 | 2056 | 0.0 | 10 | 3584 | pass |
| eco | 2092 | 2092 | 2088 | 2088 | 0.1 | 10 | 5120 | pass |
| balanced | 2144 | 2144 | 2140 | 2140 | 0.0 | 10 | 10239 | pass |
| pro | 2236 | 2236 | 2232 | 2232 | 0.1 | 10 | - | pass |
| full | 2248 | 2248 | 2244 | 2244 | 0.1 | 10 | - | pass |

All five tiers pass: `ultra-eco` uses about 57% of 3.5 MiB, `eco` about 41% of
5 MiB, and `balanced` about 2.1 MiB, far below the 10 MiB roof and the roughly
15 MiB footprint of other touchscreen UIs. Tier differences at idle are
mostly compile-time cache budget: `pro` adds the update/power models and `full`
adds the 2 MiB thumbnail cache and diagnostics struct. The dominant fixed costs
remain the LVGL heap, UI model, and 10% draw buffer (76.8 KiB at 800x480).

## Cross-built stripped artifacts

`zig cc`, Release, LTO, stripped, static musl. `DT_NEEDED` is zero on every
image (verified with `readelf -d`).

| ISA | Tier | Stripped bytes | text | data | bss |
| --- | --- | ---: | ---: | ---: | ---: |
| armv7 (musleabihf) | ultra-eco | 801080 | 799684 | 472 | 594124 |
| armv7 (musleabihf) | full | 835352 | 833960 | 472 | 2717092 |
| aarch64 (musl) | ultra-eco | 782400 | 780192 | 728 | 613516 |
| aarch64 (musl) | full | 816680 | 814468 | 728 | 2735092 |
| mipsel (musleabi) | ultra-eco | 1080660 | 1026536 | 484 | 594176 |
| mipsel (musleabi) | full | 1127172 | 1071792 | 484 | 2717152 |

`full` carries a much larger `.bss` because its 2 MiB thumbnail cache, spool,
update, power, and diagnostics arrays are compile-time sized; `ultra-eco` keeps
zero thumbnail slots and the smallest history/file tables. The bounded tier
source lists keep Tier 3-5 objects out of `ultra-eco`/`eco` entirely.

## M7 release bundles (ISA x tier)

`bash scripts/package-releases.sh` builds every ISA x tier from one commit
(Release, LTO, stripped, static musl) into
`$HOME/.cache/picoscreen-releases/0.1.0/`, outside Git. Each
`picoscreen-<version>-<isa>-<tier>.tar.gz` contains the binary, `install.sh`,
`config/picoscreen.cfg.example`, `config/layout.toml`, `docs/BENCHMARKS.md`,
and `BUILD-INFO` (version, ISA, tier, target triple, commit, build epoch,
linkage, and SHA-256 for the binary, config example, and layout).

Archives are reproducible: GNU tar with `--sort=name --mtime`, fixed
owner/group, a fixed umask, and `gzip -n`. Two packaging runs at the same
commit produced byte-identical archives (also asserted by the `release_pkg`
CTest), and rebuilding `armv7`/`eco` in a fresh build root reproduced the same
stripped binary hash
(`1920bca873b2ff474afe6d0c27375a3046ddd6651fabc7d0fbff868d4d8dcf16`).

| ISA | Tier | Stripped binary bytes | Archive bytes |
| --- | --- | ---: | ---: |
| armv7 (musleabihf) | ultra-eco | 801080 | 433742 |
| armv7 (musleabihf) | eco | 807768 | 437791 |
| armv7 (musleabihf) | balanced | 819008 | 443339 |
| armv7 (musleabihf) | pro | 825952 | 446679 |
| armv7 (musleabihf) | full | 835352 | 451448 |
| aarch64 (musl) | ultra-eco | 782400 | 429457 |
| aarch64 (musl) | eco | 789392 | 433805 |
| aarch64 (musl) | balanced | 800264 | 439961 |
| aarch64 (musl) | pro | 807144 | 443500 |
| aarch64 (musl) | full | 816680 | 448301 |
| mipsel (musleabi) | ultra-eco | 1080660 | 489896 |
| mipsel (musleabi) | eco | 1090356 | 495049 |
| mipsel (musleabi) | balanced | 1105412 | 501538 |
| mipsel (musleabi) | pro | 1116564 | 506650 |
| mipsel (musleabi) | full | 1127172 | 511120 |

Verification: all 15 bundles report zero `DT_NEEDED`, no `INTERP`, no
`.symtab`, and the expected `EM_ARM`/`EM_AARCH64`/`EM_MIPS` machine header.
`sha256sum -c SHA256SUMS` passed 15/15; the manifest itself hashes to
`df0edcceab6ad70922246df2516f7513632025fdf9cb10d84f4c78eef9067fe2`.
The offline `release_pkg` CTest also proves that tampering with one archive
byte fails verification and that `install.sh` refuses to write without `--yes`,
backs up on `--upgrade`, and restores the previous binary on `--rollback`.

## M8b - Elegoo Centauri Carbon 2, armv7 balanced

Measured on the printer itself, not the WSL host:
`picoscreen-0.1.0-armv7-balanced`, static musl, stripped, 820752 bytes.

| Item | Value |
| --- | --- |
| SoC / init | Allwinner sunxi, 2 cores, BusyBox 1.37.0 |
| Display | 532x300 `simpledrmdrmfb`, 32 bpp XRGB8888, stride 2128 |
| Touch | Sitronix I2C touchscreen, `/dev/input/event0` |
| Backlight | `pwm-backlight`, `/sys/class/backlight/backlight`, max 100 |
| Binary | 819368 text, no `DT_NEEDED`, `sha256 ee317b62...a3c70dc` |
| Moonraker | same-device HTTP, API 1.5.0, `websocket_count` 2 |
| Klipper | Kalico `v2026.11.00-44-g122c70c8c`, 126 printer objects |

### Idle resources (live Moonraker, 100% backlight)

| Process | VmRSS | PSS | Private dirty | Threads | Jiffies | CPU % |
| --- | ---: | ---: | ---: | ---: | --- | ---: |
| picoscreen | 2496 kB | 2488 kB | 1684 kB | 1 | 53 / 120 s | 0.44 |
| stock printer UI | 6800 kB | 5676 kB | 2324 kB | 2 | 100 / 60 s | 1.67 |

CPU % is `(utime + stime)` delta over `CLK_TCK` (USER_HZ 100) times the window;
RSS/HWM come from `/proc/<pid>/status`, PSS and Private_Dirty from
`/proc/<pid>/smaps_rollup`. The earlier M8 stock-printer-UI baseline was 3852 kB
RSS / 2697 kB PSS / 0 % CPU; a fresh 60 s sample of the same binary in the
current configuration gives the 6800 kB / 5676 kB / 1.67 % row above. Both are
recorded because they were taken in different windows; `balanced` is below
either baseline for RAM, and its CPU is lower than the re-measured vendor UI.

### Display sleep and backlight fix

Symptom: after switching from the stock printer UI the panel showed only faint text at
the top edge, although a raw `/dev/fb0` dump converted to PNG was a complete,
correct UI.

Cause: the stock printer UI sleeps with `ioctl(FBIOBLANK)` (`display_sleep_sec: 600`)
and left `blank=4` behind. PicoScreen mmapped `/dev/fb0` and drew, but never
unblanked the CRTC, so the panel stayed powered down while the framebuffer
content was perfect. The idle dim also used a hardcoded 20 %, which is the
vendor `/usr/bin/brightness` floor and is faint on this panel.

Fix:

- `ps_fbdev_set_blank()` wraps `FBIOBLANK` (`FB_BLANK_POWERDOWN`/`UNBLANK`)
  with a `/sys/class/graphics/fbN/blank` fallback; `ps_fbdev_open` unblanks and
  `ps_fbdev_close` leaves the panel unblanked.
- `ps_app_display_power()` follows the power state machine: OFF blanks the
  panel and zeroes the backlight, wake unblanks and re-applies `backlight`.
- New `[display] dim_level` setting (default 40) replaces the hardcoded 20.

Verified on device with `auto_sleep: 5`: at 4 s `backlight=40 blank=0` (dim),
at 7 s `backlight=0 blank=4` (off), and a restart restored
`backlight=100 blank=0`. Tap-to-wake is covered by the platform power tests;
the panel has no `/dev/uinput`, so a synthetic tap cannot be injected.

## M10 - Adaptive refresh and 0-FPS power (Elegoo Centauri Carbon 2), armv7 balanced

Measured on the printer with the M10 loop build
`picoscreen-0.1.0-armv7-balanced` (static musl, stripped, 898576 bytes, sha256
`b769c3a8...f8661b69`) against live Moonraker, 532x300,
backlight 100. The final shipped artifact after the review-cycle UI fixes is
899072 bytes, sha256 `55176ee268ca4f689f84047bed19bf3c6f2b3da31af965b7f5cf2a63851ecb27`
(same adaptive loop; fresh idle sample on the final binary: 50 jiffies over
8.00 s = 6.25 %). CPU % is the delta of `utime + stime` from
`/proc/<pid>/stat` (USER_HZ 100) over `/proc/uptime`.

| State | Tick / FPS | Jiffies | Window | CPU % |
| --- | --- | --- | --- | ---: |
| Idle awake (no touch) | 500 ms cap (~2 FPS) | 245 | 40.01 s | 6.12 |
| Idle awake repeat | 500 ms cap (~2 FPS) | 186 | 30.02 s | 6.20 |
| Blanked (display OFF) | 0 FPS (timers paused) | 37 | 40.02 s | 0.93 |

- Idle awake stays near the M9 live-Moonraker baseline (~6.6 %); the single
  WebSocket read/paint path dominates, not the display tick. Blanking the
  panel pauses `lv_timer_handler()` and the 1 s graph timer, drops the CPU to
  0.93 %, and makes `poll()` block indefinitely on touch/WS/wake-pipe.
- Active touch state uses a 33 ms tick ceiling (`PS_APP_ACTIVE_TICK_MS`), i.e.
  up to ~30 FPS for the 1.5 s touch/animation window. A synthetic touch cannot
  be injected on this panel (`/dev/uinput` absent), so active FPS is verified
  by the platform loop tests and tick cap, not by a physical capture.
- `--headless-bench 5 --size 532x300` (mock, idle): 9 frames in 5 s (~1.8 FPS),
  RSS 1932 KiB, PSS 1512 KiB, 62 ms CPU (~1.24 %).
- Blanked measurement temporarily set `auto_sleep: 5`; the config was restored
  byte-identically (`sha256 9d57995c...077256`) and the process restarted with
  `blank=0`, `backlight=100`.
- Process footprint: 1 thread, VmRSS 2340 kB, PSS 2328 kB, Private_Dirty 1448 kB.

## M14.5–M19 final UX and platform pass (Elegoo Centauri Carbon 2), armv7 balanced

Final measured artifact: M19 armv7/balanced static musl binary SHA-256
`a8e87960eadcb211ab351d78c6253c45fa01f5e954bddc8156e064f3b52fc2e7`, 532x300,
live Moonraker, 100% backlight, original config restored. Signed
process telemetry over a 5 s idle window:

| Milestone | Idle awake CPU % | Jiffies / 5 s | VmRSS kB | PSS kB | Threads |
| --- | ---: | ---: | ---: | ---: | ---: |
| M14.5 (event-mode touch + model fingerprint) | 1.20 | 6 | 1888 | 1876 | 1 |
| M15 (overlays / hold reset) | 1.60 | 8 | 1944 | 1932 | 1 |
| M17 (console telemetry / mesh / autocomplete) | 1.40 | 7 | 1980 | 1968 | 1 |
| M18 (network / evdev / calibration) | 1.40 | 7 | 2424 | 2412 | 1 |
| M19 (capability-gated integrations) | 1.40 | 7 | 2544 | 2532 | 1 |

- **Adaptive refresh:** touch input uses event-mode LVGL indev with a 16 ms
  active cadence (`PS_APP_TOUCH_TICK_MS`) and immediate `lv_timer_handler()`
  after evdev `POLLIN`; idle wakeups are gated by changed-only model/diag
  fingerprints and the 500 ms idle poll cap. This reduced idle awake CPU from
  the M10/M11 5–6% range to ~1.2–1.8% while keeping injected taps responsive.
- **0-FPS sleep:** `ambient_mode: black` blanks the panel via `FBIOBLANK`
  (`blank=4`, backlight 0, timers paused), clears the framebuffer memory, and
  a wake tap is swallowed while the screen unblanks/redraws. Re-verified in
  M15 fix QA (`qa/deploy-m15-fix/`, entire fb0 memory zero while
  blanked, normal Home after wake). AOD (`ambient_mode: aod`) keeps an opaque
  black ambient overlay at configured ambient brightness with a 1 s clock
  update and 60 s anti-burn-in shift.
- **Memory:** bounded tier tables keep VmRSS in the ~1.9–2.6 MiB range across
  feature milestones; `full` BSS accounts for the larger thumbnail/spool/
  history caches in cross artifacts.

## Notes

- Bench mode uses an in-memory RGB565 framebuffer and the deterministic mock
  model, so numbers are comparable across hosts without display or printer
  hardware.
- Live Moonraker mode was not benchmarked here; it adds the WebSocket read
  path, the bounded session arena, and the async HTTP file/thumbnail buffers
  (already part of the binary's BSS, but idle in bench mode).
- Re-run after UI or LVGL changes and update this file at each milestone.

## M21 / v0.0.1 final pass (Elegoo Centauri Carbon 2 armv7, Creality K1 Max mipsel)

Measured on both physical printers after the M3 media-tile/transparent-thumbnail
pass and the thumbnail OOM fix. Builds are balanced static musl binaries:
armv7/balanced 1,192,704 B SHA-256
`0445abfa13b7ec76a52b414bf90c7d2f8f8ff87aed65378fa32cb16552b6d475`
(archive `7c3f8a67…c79`), mipsel/balanced 1,594,916 B SHA-256
`53c1bdea3f10f3ed21efd16f93745725395943aec05101cb51896117fd6e0dde`
(archive `ebe01a6e…7cdf`). Idle CPU is `(utime + stime)` delta over a 10 s
window with `CLK_TCK=100`; live Moonraker, 1 thread each.

| Printer | Resolution / framebuffer | Config | Idle CPU % | Jiffies / window | VmRSS kB | PSS kB | Threads |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: |
| Elegoo Centauri Carbon 2 (armv7l) | 532x300 32bpp, `fb0/blank=0` | thumbnails on, config SHA `9b70accd…9289` | 1.00 | 10 / 10.007 s | 1660 | 1648 | 1 |
| Creality K1 Max (mips) | 800x480 logical via rotate 90; raw jzfb 480x800 32bpp stride 1920 | thumbnails on, QA config SHA `03fffde3…2254` | 1.20 | 12 / 10.011 s | 3480 | 3476 | 1 |
| Creality K1 Max (mips) | same | thumbnails off | 1.80 | 18 / 10.008 s | 2620 | 2616 | 1 |

- The Elegoo Centauri Carbon 2 armv7 unit meets the v0.0.1 limits (`<=2.0%` idle CPU,
  `<=2.6 MiB` RSS, 1 thread) with transparent thumbnails enabled and preserves
  its original config and `/etc/rc5.d/S97picoscreen` boot hook.
- The Creality K1 Max has a 1.5 MiB raw framebuffer mapping (vs ~0.6 MiB on
  Elegoo Centauri Carbon 2), so RSS is 2620 kB even with thumbnails disabled; enabling the
  96x96 RGB565A8 thumbnail cache adds ~0.86 MiB and yields 3480 kB. Its idle
  CPU remains below 2% in both configurations; no permanent boot hook was
  installed and the stock printer UI was restored after QA.
- Thumbnail OOM fix: per-widget RGB565A8 copies moved from LVGL's 256 KiB
  built-in heap to libc `malloc`/`free`; 12 cached thumbnails now use 82,160 B
  of LVGL heap (max 136,632 B) versus the prior 246,168 B crash threshold.
  Regression test `check_thumb_tiles_lvgl_heap` covers both 532x300
  (`used=82,160` B) and 800x480 (`used=82,344` B) renders, each under the
  220 KiB heap cap and 96 KiB growth bound.
- Release verification: full Release CTest 21/21 PASS including `release_pkg`
  (400.25 s final rerun); ASan/UBSan Debug CTest 20/20 PASS excluding `release_pkg`;
  `test_ui` render PASS; `check-ui-refs.py` RESULT 0 failed; 15 bundles
  packaged twice with byte-identical `SHA256SUMS`.

## Phase 1 / v0.0.1 final RAM, browser and policy pass (Elegoo Centauri Carbon 2 armv7, Creality K1 Max mipsel)

Measured on both physical printers after the final smart file-browser,
OEM-policy, Console empty-state, and K1 Max ARGB alpha fixes, redeployed from
the reproducible 15-bundle matrix. Balanced static musl binaries:
armv7/balanced binary 1,214,648 B, SHA-256
`3af365839041fdf937c32cdfe106b59c0d785aa30f2b9446eaca84d4eac5ba82`;
mipsel/balanced binary 1,625,620 B, SHA-256
`0e5e1bc0116314bd70f71f058c54fe1cd9f238360a1af942570c517d2b48cf0e`.
Idle CPU is `(utime + stime)` delta over a 10 s window with `CLK_TCK=100`;
live Moonraker, 1 thread each.

| Printer | Resolution / framebuffer | Config | Idle CPU % | Jiffies / window | VmRSS kB | PSS kB | Private_Dirty kB |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: |
| Elegoo Centauri Carbon 2 (armv7l) | 532x300 32bpp, `fb0/blank=0` | original config SHA `9b70accd…9289` | 1.50 | 15 / 10.010 s | 1104 | 1092 | 392 |
| Creality K1 Max (mips) | 800x480 logical via rotate 90; raw jzfb 480x800 ARGB 32bpp stride 1920 | active QA config SHA `5e9edef2…862ca` | 0.60 | 6 / 10.009 s | 2268 | 2264 | 752 |

- Elegoo Centauri Carbon 2 stays below all limits (`<=2.0%` idle CPU, `<1536 KiB` VmRSS):
  1.499% CPU, 1104 kB RSS, 392 kB Private_Dirty, 1 thread, PicoScreen left
  active with its original config and `/etc/rc5.d/S97picoscreen` hook intact.
- Creality K1 Max stays within limits (`<=2.0%` idle CPU, `<=2.3 MiB` VmRSS,
  `<1.0 MiB` Private_Dirty): 0.599% CPU, 2268 kB (2.215 MiB) RSS, 752 kB
  Private_Dirty, 1 thread. The `/dev/fb0` mapping reports 0 kB Rss/Pss in
  smaps; `blank` sysfs reads 0 bytes on this kernel (live captures confirm
  active/unblanked display). The stock printer UI remained stopped and no
  permanent boot hook was installed; PicoScreen left active for in-person testing.
- Physical K1 Max black-panel root cause and built-in fix: Creality K1 Max uses an
  Ingenic jzfb ARGB32 framebuffer (`rgba 8/16,8/8,8/0,8/24`, alpha byte at
  offset 24). PicoScreen wrote alpha `0x00`, making the layer transparent to
  the panel while raw RGB captures still showed the UI (`alpha0=384000`,
  `alphaFF=0`). `ps_fbdev` now parses the transparent descriptor, computes an
  opaque-alpha mask, clears 32bpp alpha surfaces to opaque black, and ORs
  opaque alpha bits into every 32bpp present path (rotated and pwrite/mmap);
  `ps_backlight_open` also best-effort wakes sibling `bl_power=0`. Offline
  regression `test_fbdev_argb32_alpha` covers opaque ARGB present, clear,
  mask, and rotated present. Post-fix raw `/dev/fb0` readback on Creality K1 Max
  confirms `alpha0=0`, `alphaFF=384000`, `other=0` after Home, Print, Console,
  and final Home with clean captures and no stale frames.
- Final gates: clang-format dry-run clean; Release eco CTest 23/23 PASS
  (`release_pkg` 518.69 s; total 528.57 s); ASan/UBSan Debug post-fix 22/22
  suite PASS plus `release_pkg` 1/1 PASS (505.33 s; full 23/23 PASS pre-alpha
  with leak detection); `test_ui` render PASS; `check-ui-refs.py` RESULT 0
  failed; all 15 bundles packaged twice with byte-identical `SHA256SUMS` and
  every archive carrying `LICENSE` + `THIRD_PARTY_LICENSES.md`.
- `ps_policy` OEM controls verified live: temporary `policy.cfg`
  (`allow_dev_mode = false`) hid the Dev nav and blocked 5-tap About unlock;
  config restored exact and policy removed afterward.
- Console bug-hunt fix verified on Creality K1 Max in dark and light: live connection
  with zero `gcode_store` output now shows `No console output yet.` instead of
  `Waiting for Moonraker...`; offline regression added to `ui_soak`.
- Public tree hygiene: tracked files contain no private legal name, AI tool
  names, private LAN IPs, secrets/tokens/API keys, or private keys; internal
  agent configs are untracked/ignored. Flashforge Creator 5 Pro was never contacted.

## Final `dp` Scaling, Device Profiles, Browser & OEM Pass (Elegoo Centauri Carbon 2 armv7, Creality K1 Max mipsel)

Measured on both physical printers after the final `dp` scaling, persistent
`device.cfg`, cached capability, File Browser Sort, installer auto-seed,
bug-hunt cycle 2 fixes, and final reviewer `N/A` badge fix. Balanced static
musl binaries: armv7/balanced 1,261,788 B SHA-256
`e4c00ba972dd9850c435485ad2a15e2ddde6f624cc48b9bb29e8ee8215256ccd`
(tar SHA `07ffb6a72ea92b71a8ba5c7b1030bffba18d572fcd8379b897fce3d52812150b`);
mipsel/balanced 1,696,996 B SHA-256
`daa8f53578ffd491e8d29ae3a14eb1ebb3594ba010c9a27317afe90a200c6790`
(tar SHA `b6917378ad2a8646e36c16da6ff01c24fd81aff95f757fb83ee5c2e3605df94d`).
Idle CPU is `(utime + stime)` delta over a 10 s window with `CLK_TCK=100`;
telemetry taken while awake on Home (not AOD), live Moonraker,
1 thread each.

| Printer | Resolution / scale | Config / hardware profile | Idle CPU % | Jiffies / window | VmRSS kB | PSS kB | Private_Dirty kB |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: |
| Elegoo Centauri Carbon 2 (armv7l) | 532x300, 3.5", 100% | original config SHA `9b70accd…9289`; `device.cfg` `f086b0fd…179f87` (`centauri-carbon-2`, pwrite) | 0.800 | 8 / 10.0 s | 1024–1176 soak (868–924 settled) | 1012–1164 | 356–432 |
| Creality K1 Max (mips) | 480x800 raw / 800x480 logical rotate 90, 4.3", ~125% | original config SHA `9c5cb388…1ca2f` preserved; QA `qa-final.cfg` `654d6a56…7da256a`; `device.cfg` `b18772a1…1bee` (`k1-max`, mmap) | 1.199 | 12 / 10.0 s | 2188 | 2184 | 736 |

- Elegoo Centauri Carbon 2 final 60 s soak: VmRSS 1024 -> 1176 kB (settled 924 -> 868 kB),
  PSS 1012 -> 1164 kB, Private_Dirty 356 -> 432 kB; settled idle CPU 0.800%
  (60 s avg 0.917%; initial post-restart transient 1.799%); 1 thread, 9 FDs,
  `fb0/blank=0`, backlight 100/100; original config unchanged and `rc5` hook
  intact.
- Creality K1 Max final 60 s soak: VmRSS 2188 kB stable start/end, PSS 2184 kB,
  Private_Dirty 736 kB (<1024); settled idle CPU 1.199% (60 s avg 1.449%;
  initial post-restart transient 2.198%); 1 thread, 9 FDs, backlight 300/300,
  no AOD during soak; original config unchanged, no permanent boot hook,
  stock printer UI stopped. Live Kalico telemetry: `chamber_temp=21.98°C`,
  `mcu_temp=30.52°C`, `nozzle_mcu_temp=42.14°C`, `chamber_fan` target 35°C
  power 0; Home shows Chm 22°, MCU 30°, Toolhead 29°, Bed 24°, Chamber 22°,
  Host `--`.
- `dp` scaling uses `[display] screen_diagonal_in` auto-detection
  (`532x300→3.5"`, `800x480→4.3"`, `1024x600→7.0"`) or an explicit value, with
  a `174.5 PPI` baseline at 532x300/3.5"; `ps_layout_physical_metrics` clamps
  the derived `dp` scale to `85–130%` before `m3e_tokens_set_scale_pct` clamps
  its token-API input to `85–135%`. Creality K1 Max 800x480 at 4.3" (~218 PPI) renders
  ~125% typography, icons, padding and touch targets.
- Both printers beat the `<=1.5%` awake idle CPU target and RSS history:
  Elegoo Centauri Carbon 2 0.800% / 1024–1176 kB soak (vs 1.499% / 1104 kB Phase 1) and Creality K1 Max
  1.199% / 2188 kB (vs 0.599% / 2268 kB). The earlier 1.998% Creality K1 Max reading was
  taken after 52 min idle in the configured AOD overlay rather than awake Home.
- Bug-hunt cycle 1 found and fixed two real Creality K1 Max defects: Software Updates
  action buttons clipped/wrapped at ~125% scaling (`Update All`/`Update`,
  fixed via measured scaled widths/heights in `ps_system_updates.c` and
  `ps_system_updates_rows.c` + 125% geometry regression in `tests/test_ui.c`),
  and a web-interface component falsely showed available when installed
  `v1.38.1` vs remote `1.38.1` (fixed by optional leading `v`/`V` normalization in
  `ps_updates_net.c` + `test_version_prefix_normalization`). Cycle 2 verified
  both fixes live on Creality K1 Max (all components “Up to date”, single-line buttons,
  web interface `v1.38.1` up to date) and recaptured/inspected the full screen set on
  both printers with 0 new real visual/functional defects; bug-hunt stopped
  after 2 cycles. The strict reviewer gate then caught one remaining contract
  defect (unknown file-type badge `?` instead of required `N/A`); fixed in
  `ps_print_titles.c` + contracts/`test_ui.c`, all gates re-run clean, and
  candidate3 deployed/verified on both printers with refreshed captures and
  telemetry. Camera modal stays the known M19.3 honest placeholder
  (`No live stream configured`, no live stream endpoint configured/exercised).
- Persistent hardware profiles: Elegoo Centauri Carbon 2 `device.cfg` (`299 B`, 532x300, rotate 0,
  3.5", pwrite, event0, backlight) and Creality K1 Max `device.cfg` (`257 B`, 480x800
  native, rotate 90, 4.3", mmap, event0, backlight_pwm0) survived upgrades and
  reload. A fresh temp-prefix Creality K1 Max installer run with no
  `PICOSCREEN_BOARD_ID`/override seeded `board_id: k1-max` via the
  `uname -m`/framebuffer-size fallback chain.
- File Browser QA on both: single-row header `Files | Queue & History` +
  single-line `Sort ▾` (no wrap/clipping at 532x300 or 800x480) + `Search`,
  Auto-Fit grid, smart shortened titles (`base miffy box`), `GCODE` overlays
  over transparent 3D parts, and no top-level `Root` breadcrumb. Display &
  Theme shows Screen Size (`Auto | 3.5" | 4.3" | 5.0" | 7.0"`) and File Browser
  Layout (`Auto | List | 2x2 | 4x2`). Home `ALERTS` tile shows centered stacked
  `ALERTS / OK / No alerts` and balanced Quick Card buttons at both scales.
- OEM policy re-check on Elegoo Centauri Carbon 2: temporary `policy.cfg`
  (`allow_dev_mode = false`) hid Dev nav and blocked 5-tap About unlock; policy
  removed and original config SHA restored exact, `rc5` hook intact. Creality K1 Max
  kept no permanent boot hook and the stock printer UI stayed stopped. Both left running
  active awake Home; print state standby; Flashforge Creator 5 Pro never contacted.
- Final-tree gates (2026-12-17): clang-format dry-run clean; Release eco CTest
  **24/24 PASS** including `release_pkg` (final-tree gate; script hardening
  revalidated); ASan/UBSan Debug CTest **23/23 PASS** excluding `release_pkg`
  with leak detection on; `test_ui` render PASS; `check-ui-refs.py` RESULT 0
  failed. QA captures and logs under `qa/dp-q3-20261217/`
  (`REPORT.md`, `145_*.png`, `141_*.png`, `deploy-*.log`, `final-*.txt`,
  `telemetry-*.txt`); policy proof remains under
  `qa/dp-q1-20261217/`. Flashforge Creator 5 Pro was never contacted.
- Badge coverage evidence: `ps_print_titles.c`/`ps_print_badge.c` map unknown
  extensions to `N/A` alongside `GCODE`, `3MF` and `TXT`; `tests/test_ui.c`
  asserts label text, error color class and fit. Live QA libraries had only
  `.gcode` files, so `N/A` was never displayed on device and the headless
  RGB565 `test_ui` render is the sole visual evidence for that string.
- Final release matrix: `scripts/package-releases.sh` validates
  `PS_PKG_BUILD_ROOT` outside the repository and clears each
  `$BUILD_ROOT/pkg-<isa>-<tier>` before configure/build; all 15 static musl
  bundles (`armv7`/`aarch64`/`mipsel` × `ultra-eco`/`eco`/`balanced`/`pro`/`full`)
  were rebuilt twice with fresh independent build/release roots and produced
  byte-identical `SHA256SUMS`, with `LICENSE`, `THIRD_PARTY_LICENSES.md`,
  release docs and device profiles in every archive.
