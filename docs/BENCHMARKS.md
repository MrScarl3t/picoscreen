# PicoScreen Benchmarks

Status: M6b (Tier 3-5 modules and full five-tier verification). Reproduce with `scripts/bench-tiers.sh`.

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

| Tier | RSS KiB | HWM KiB | PSS KiB | Private dirty KiB | CPU % | Frames | Budget KiB | Result |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| ultra-eco | 2060 | 2060 | 2056 | 2056 | 0.0 | 10 | 3584 | pass |
| eco | 2092 | 2092 | 2088 | 2088 | 0.1 | 10 | 5120 | pass |
| balanced | 2144 | 2144 | 2140 | 2140 | 0.0 | 10 | 10239 | pass |
| pro | 2236 | 2236 | 2232 | 2232 | 0.1 | 10 | - | pass |
| full | 2248 | 2248 | 2244 | 2244 | 0.1 | 10 | - | pass |

All five tiers pass: `ultra-eco` uses about 57% of 3.5 MiB, `eco` about 41% of
5 MiB, and `balanced` about 2.1 MiB, far below the 10 MiB roof and the roughly
15 MiB footprint of HelixScreen and GrumpyScreen. Tier differences at idle are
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

## Notes

- Bench mode uses an in-memory RGB565 framebuffer and the deterministic mock
  model, so numbers are comparable across hosts without display or printer
  hardware.
- Live Moonraker mode was not benchmarked here; it adds the WebSocket read
  path, the bounded session arena, and the async HTTP file/thumbnail buffers
  (already part of the binary's BSS, but idle in bench mode).
- Re-run after UI or LVGL changes and update this file at each milestone.
