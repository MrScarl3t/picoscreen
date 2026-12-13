# PicoScreen Benchmarks

Status: M6a (universal Linux runtime). Reproduce with `scripts/bench-tiers.sh`.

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
| ultra-eco | 2056 | 2056 | 2052 | 2052 | 0.1 | 10 | 3584 | pass |
| eco | 2080 | 2080 | 2076 | 2076 | 0.1 | 10 | 5120 | pass |
| balanced | 2100 | 2100 | 2096 | 2096 | 0.1 | 10 | - | pass |
| pro | 2124 | 2124 | 2120 | 2120 | 0.1 | 10 | - | pass |
| full | 2124 | 2124 | 2120 | 2120 | 0.1 | 10 | - | pass |

Both enforced roofs pass with margin: `ultra-eco` uses about 57% of 3.5 MiB and
`eco` about 41% of 5 MiB. Tier differences are within run-to-run noise at idle;
the dominant fixed costs are the LVGL heap, the UI model, and the 10% draw
buffer (76.8 KiB at 800x480).

## Cross-built stripped artifacts

`zig cc`, Release, LTO, stripped, static musl. `DT_NEEDED` is zero on every
image (verified with `readelf -d`).

| ISA | Tier | Stripped bytes | text | data | bss |
| --- | --- | ---: | ---: | ---: | ---: |
| armv7 (musleabihf) | ultra-eco | 798816 | 797428 | 472 | 594124 |
| armv7 (musleabihf) | eco | 805536 | 804144 | 472 | 896492 |
| aarch64 (musl) | ultra-eco | 780424 | 778216 | 728 | 615492 |
| aarch64 (musl) | eco | 787416 | 785208 | 728 | 914996 |
| mipsel (musleabi) | ultra-eco | 1077748 | 1023692 | 484 | 594176 |
| mipsel (musleabi) | eco | 1087444 | 1033004 | 484 | 896544 |

`eco` carries larger `.bss` because its file, queue, and thumbnail caches are
compile-time arrays sized by the tier budget; `ultra-eco` keeps the smallest
history/file tables.

## Notes

- Bench mode uses an in-memory RGB565 framebuffer and the deterministic mock
  model, so numbers are comparable across hosts without display or printer
  hardware.
- Live Moonraker mode was not benchmarked here; it adds the WebSocket read
  path, the bounded session arena, and the async HTTP file/thumbnail buffers
  (already part of the binary's BSS, but idle in bench mode).
- Re-run after UI or LVGL changes and update this file at each milestone.
