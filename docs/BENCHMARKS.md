# PicoScreen Benchmarks

Status: M7 (reproducible ISA x tier release bundles and rollback verification).
Reproduce with `scripts/package-releases.sh` and `scripts/bench-tiers.sh`.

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

## Notes

- Bench mode uses an in-memory RGB565 framebuffer and the deterministic mock
  model, so numbers are comparable across hosts without display or printer
  hardware.
- Live Moonraker mode was not benchmarked here; it adds the WebSocket read
  path, the bounded session arena, and the async HTTP file/thumbnail buffers
  (already part of the binary's BSS, but idle in bench mode).
- Re-run after UI or LVGL changes and update this file at each milestone.
