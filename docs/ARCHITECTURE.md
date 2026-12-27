# PicoScreen Architecture

Pure C11 + LVGL 9.6 static `musl` kiosk UI for Klipper/Kalico/Moonraker.
Single-thread non-blocking POSIX `poll()` runtime; zero runtime deps (`DT_NEEDED`).

> **Pointers:** [`../picoscreen_master_roadmap_execution_plan.md`](../picoscreen_master_roadmap_execution_plan.md) · [`third_party/m3_factory/docs/ARCHITECTURE.md`](../third_party/m3_factory/docs/ARCHITECTURE.md)

## Repo Tree

```text
CMakeLists.txt                   # tiers, libraries, tests (43 ctest entries w/ zig)
cmake/ps_lv_conf.h               # LVGL overrides (LV_MEM_SIZE = 320 * 1024) [3 | 38]
cmake/toolchains/                # static musl zig cc: armv7, aarch64, mipsel, x86_64
src/core/                        # types, snapshot, intent, i18n, PNG, thumb cache [44 | 5083]
src/config/                      # picoscreen/printers/device cfg, policy, settings.def [29 | 3599]
src/layout/                      # layout.toml, hw_guard AST, breakpoints, metrics [8 | 937]
src/net/                         # HTTP/WS/TLS, yyjson, session, cmd, Moonraker [76 | 9822] (src/net/ps_url.c PROTECTED)
src/platform/                    # fbdev, evdev, backlight, Wi-Fi, USB mount, host metrics [23 | 3555]
src/probe/                       # read-only ps-probe diagnostic CLI [1 | 92]
src/ui/                          # facade, nav, m3 bridge, shell, overlays, thumb/png [64 | 14192]
  widgets/                       # button, card, inputs, modal, nav, viz, temp dialog [19 | 5620]
  screens/                       # Home, Print, Console, Spools, System, Modals, Camera [152 | 21227]
src/app/                         # main, poll() loop, runtime, files, USB, updates [55 | 7820]
sim/                             # SDL2 simulator, headless bench/snapshot, mock [9 | 953]
tests/                           # offline unit, UI, platform, loopback, shell tests [155 | 29943]
scripts/                         # sync-m3-factory.sh, check-source-policy.py, check-ui-refs.py [19 | 3163]
packaging/                       # install.sh, initd, switch, release helpers [8 | 2643]
assets/                          # i18n/*.json catalogs (5 files)
docs/                            # ARCHITECTURE, STATUS, BENCHMARKS, INSTALL, OEM_GUIDE [15 | 3085]
third_party/                     # lvgl, yyjson, m3_factory, m3_factory.sha256 — PROTECTED
audit/                           # audit/hw-qa-* & local review notes — LOCAL-ONLY / PROTECTED
.codegraph/ .opencode/ .gemini/  # local tooling state — LOCAL-ONLY
```

## Task -> Exact Files -> Test Command

| Task | Exact Files | Test Command |
| :--- | :--- | :--- |
| UI screen / widget edit | `src/ui/screens/ps_*.{c,h}`, `src/ui/widgets/ps_*.{c,h}`, `src/ui/ps_ui_*.{c,h}` | `ctest --test-dir "$BUILD" -j"$(nproc)" --output-on-failure -R '^(ui|ui_m3|ui_soak)$'` |
| M3 wrapper lookup | `src/ui/ps_ui_m3.{c,h}`, `src/ui/widgets/ps_ui_{button,card,inputs,modal,nav,viz}.{c,h}`, `src/ui/ps_ui_segments.c` | `ctest --test-dir "$BUILD" --output-on-failure -R '^ui_m3$'` |
| `ps_app_*` loop / net / USB / updates | `src/app/ps_app_{loop*,files*,usb,updates*,self_update*}.{c,h}`, `src/net/ps_*.{c,h}` | `ctest --test-dir "$BUILD" -j"$(nproc)" --output-on-failure -R '^(platform|app_config|app_switch|files|http_async|ws|updates_net|update_flow|update_manifest)$'` |
| Thumb cache / camera / PNG | `src/core/ps_thumb_cache.{c,h}`, `src/core/ps_png_*.{c,h}`, `src/ui/ps_ui_thumb.c`, `src/ui/ps_ui_png.{c,h}`, `src/ui/screens/ps_camera_*.{c,h}` | `ctest --test-dir "$BUILD" --output-on-failure -R '^(thumb_cache|ui)$'` |
| CMake / tiers | `CMakeLists.txt`, `cmake/ps_lv_conf.h`, `scripts/check-tier-strip.sh` | Full 3-tier build + `ctest -j"$(nproc)" --output-on-failure --no-tests=error -E '^release_pkg$'` |
| `m3_factory` sync | `bash scripts/sync-m3-factory.sh --source ../m3_factory --ref v*_*` (updates `third_party/m3_factory{,.sha256}`) | `python3 scripts/check-source-policy.py` + full 3-tier build & `ctest` |

## Do Not Re-Create / Reuse

| Helper / Pattern | Location | Notes |
| :--- | :--- | :--- |
| `ps_ui_option_bar` | `src/ui/ps_ui_segments.c:291` (`ps_ui_util.h:132`) | Shared segmented/option selector (e.g., spools sorter, Display rows) |
| `ps_ui_chip` | `src/ui/ps_ui_segments.c:27` (`ps_ui_util.h:149`) | Shared tonal pill/chip helper |
| `ps_ui_m3_button_face` | `src/ui/widgets/ps_ui_button.c:308` (`ps_ui_button.h:35`) | Access underlying button face styling target |
| `ps_ui_m3_switch_create` / `checkbox` / `radio` | `src/ui/widgets/ps_ui_inputs.c:37,57,95,107` (`ps_ui_inputs.h`) | Managed M3 input template wrappers + radio group |
| `s_surface_fill` | `src/ui/ps_ui_m3.c:37,353,482` | Single shared fill style (`ps_ui_m3_apply_fill()`); do not duplicate style arrays |
| Lightweight keyboard keys | `src/ui/screens/ps_text_keyboard.c` (258 LOC) | Reusable alphanumeric/symbol touch keyboard; avoid heavy per-key templates |
| Lazy `m3_tpl_menu` | `src/ui/screens/ps_print_header.c:130,168,177` | Create popup menu on demand, destroy on close |
| `lv_textarea` mirrors + `m3_ime_bridge_t` | `ps_console_macros.c` (search bar mirror), `ps_console_terminal.c`, `ps_system_network.c`, `ps_system_network_config.c` | Keep `lv_textarea` backing in sync with M3 text/search fields via `m3_ime_bridge_*` |

## Invariants & Protected Paths

- **LVGL heap:** `LV_MEM_SIZE = (320 * 1024)` in `cmake/ps_lv_conf.h:18` (overrides untouched `third_party/lvgl/lv_conf.h` 224 KiB). Keep large rasters outside the LVGL heap; zero per-frame `malloc`.
- **Protected / locked paths:**
  - `third_party/**` (read-only; edit upstream `m3_factory` only, re-vendor via `scripts/sync-m3-factory.sh`).
  - `third_party/m3_factory.sha256` pinned at `v1.5.0_4` (`8bbf747`, 155 files); upstream tags must use `v*_*` format.
  - `src/net/ps_url.c` — protected; do not touch without explicit task scope.
  - `audit/hw-qa-*` — local-only protected hardware QA records; never commit or modify.
- **Policy & style:** 0 mutual C-file call pairs; 0 raw `lv_obj_set_style_*` or 6-digit hex in `src/ui/`; `-Wall -Wextra -Werror -Wpedantic`; offline tests only; no secrets or private IPs.
- **Tiers:** exactly one of `ultra-eco`, `eco` (default), `balanced`, `pro`, `full`; tiers 1–2 `-Oz`, 3–5 `-Os`; TLS allowed only on tiers 4–5 (`pro`/`full`).
- **WSL2 builds:** run Linux builds/tests via `wsl.exe` / WSL2 bash into Linux cache dirs, never on `/mnt/c`.
- **Printer safety:** Centauri Carbon 2 (`armv7`, BusyBox), K1 Max (`mipsel`); hard ban on Flashforge Creator 5 Pro.

## Exact Build / Test Dirs & Commands

- Build dirs (WSL2):
  - `/tmp/ps-build-ultra-eco` (symlink to `$HOME/.cache/picoscreen-build/ps-build-ultra-eco`)
  - `/tmp/ps-build-balanced` (symlink to `$HOME/.cache/picoscreen-build/ps-build-balanced`)
  - `$HOME/.cache/picoscreen-build/full`
- Format check: `clang-format --dry-run --Werror <touched .c/.h>`
- Source policy: `python3 scripts/check-source-policy.py`
- Build & full fast suite (per tier):
  ```sh
  cmake --build "$BUILD" -j"$(nproc)"
  ctest --test-dir "$BUILD" -j"$(nproc)" --output-on-failure --no-tests=error -E '^release_pkg$'
  ```
- Memory/fragmentation lines: `grep -E 'MEM .* max=|frag=' "$BUILD/Testing/Temporary/LastTest.log"`
- Release / visual checks (phase exit): `ctest -R '^release_pkg$'`, `scripts/check-ui-refs.py`, `scripts/check-tier-strip.sh`.

## Skip List (Do Not Read / Scan)

- `third_party/**` (read only `third_party/m3_factory/docs/ARCHITECTURE.md` or a specific API header when needed)
- `src/ui/ps_ui_symbol_fonts.c` (6,121 LOC generated font tables)
- `audit/` (local-only QA captures & notes)
- `.codegraph/` and `.codegraph-wsl/`
- Build caches (`build/`, `$HOME/.cache/picoscreen-build/`, `/tmp/ps-build-*`)
- Rendered PPM/PNG dumps (`/tmp/picoscreen-uiref/`, screenshots)

## Runtime Data Flow (Summary)

```text
picoscreen.cfg / printers.cfg / layout.toml
  -> src/app (single-thread poll() loop, LVGL tick, touch/ws/self-pipe)
  -> src/net (Moonraker HTTP/WS + bounded JSON -> immutable snapshot)
  -> src/ui (lv_subject/lv_observer -> screens -> widgets -> m3_factory)
  -> src/platform (fbdev, evdev, backlight, Wi-Fi, USB) | sim/ (SDL2/headless)
```

`src/net` never touches UI objects; `src/ui` never performs I/O. UI intents pass
`src/core/ps_intent*` validation (caps, bounds, tier, 2 s freshness; `ESTOP` bypasses freshness/state).
