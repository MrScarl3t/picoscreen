# Architecture & Navigation Map

`m3_factory`: C11 + LVGL 9.6, branch `1.5.0`, 53 templates / 65 CTest targets. Read this before searching the repo.

## Task -> Exact Files -> Command

| Task | Exact Files | Command (WSL2/Linux) |
| --- | --- | --- |
| Edit template | `templates/m3_tpl_<name>.{h,c}`, `tests/test_<name>.c` | `python3 scripts/check_m3_policy.py --component <name> && bash scripts/verify_component.sh <name>` |
| Add template | `templates/m3_tpl_<name>.{h,c}`, `tests/test_<name>.c`, `templates/enabled.cmake` | `bash scripts/verify_component.sh <name>` (auto-registers temporarily in gate) |
| Edit core / addon | `core/m3_<mod>.{h,c}`, `tests/test_<mod>.c` (or `tests/test_core.c`), `CMakeLists.txt` if new `.c` | `bash scripts/verify_component.sh --all` (or `sh scripts/<mod>.sh build/release`) |
| Run single test | `tests/test_<name>.c` (or `scripts/<mod>.sh`) | `ctest --test-dir /tmp/m3_factory-build/release -R '^test_<name>$' --output-on-failure` |
| Run full gate | All tracked C/H/templates/tests | `python3 scripts/check_m3_policy.py --all && bash scripts/verify_component.sh --all` |
| Bump / tag release | `VERSION`, `core/m3_factory_version.h`, `.github/workflows/bump-version.yml` | `sh scripts/bump-version.sh [--base X.Y.Z] [--dry-run]` (CI tags `v<base>_<rev>` on push unless `[skip bump]`) |

## Fast WSL2 Commands

```bash
python3 scripts/check_m3_policy.py --all               # Policy check (enabled templates + motion tokens)
python3 scripts/check_m3_policy.py --component <name>  # Single-component policy check
bash scripts/verify_component.sh <name>                # Format + policy + Release/ASan bwrap + PNGs
bash scripts/verify_component.sh --all                 # Full 65/65 gate + clang-format-18 + PNGs
```

## Layout & Vendoring Contract

`[files | LOC]` excludes `build/` and `.git/`. `SYNCED` = exported by PicoScreen's `scripts/sync-m3-factory.sh` via `git archive`.

```text
m3_factory/
├── CMakeLists.txt           # Static lib m3_factory, m3_enable(), gallery, 65 CTest targets [1 | 91] [SYNCED]
├── LICENSE, NOTICE          # Apache-2.0 + Material attribution [2 | 217] [SYNCED]
├── README.md, VERSION       # Catalog overview & release version (<base>_<rev>) [2 | 117] [TRACKED]
├── m3_lv_conf.h             # Standalone LVGL 9.6 build config [1 | 30] [TRACKED]
├── .clang-format, .github/  # clang-format-18 rules & bump-version workflow [2 | 68] [TRACKED]
├── core/                    # Tokens, theme, motion, fonts, icons, addon hooks [35 | 24,201] [SYNCED]
├── templates/               # enabled.cmake + 53 × m3_tpl_<name>.{h,c} [107 | 27,936] [SYNCED]
├── docs/                    # ARCHITECTURE.md, INTEGRATION_GUIDE.md, 8 foundation notes [10 | ~420] [SYNCED*]
├── tests/                   # 53 template + 11 core/addon C tests + 1 Python diff test [65 | 7,525] [TRACKED]
├── gallery/                 # main.c, png_check.c, registry.h.in [3 | 195] [TRACKED]
├── screenshots/             # 53 dirs × 6 PNG baselines + INDEX.md [319 | 5.4 MB] [TRACKED]
└── scripts/                 # Gate/policy/PNG/bump/symbols tools + 6× *.sh wrappers [12 tracked] [TRACKED]
```

\*`docs/SOL_REVIEW_PROMPT.md` is `[IGNORED]` and not vendored.
**DO NOT BREAK:** `SUBSET="CMakeLists.txt LICENSE NOTICE core docs templates"`, `v*_*` tags, flat `core/` and `templates/` (no `include/`+`src/` split, no category subdirs). Safe outside vendoring: `tests/`, `gallery/`, `screenshots/`, `scripts/`, `README.md`, `.github/`.

## Layer Rules & Include DAG

- **`templates/` → `core/` only:** Only `"m3_core.h"` + own `"m3_tpl_<name>.h"`. Zero cross-template includes or `m3_component*` factories.
- **`core/m3_core.h` umbrella:** `m3_{color,dp,elevation,field,material_symbols_subset,motion,ripple,shape,theme,type}.h` + `<lvgl/lvgl.h>`. **Zero `core/*.h` headers include `"m3_core.h"`.**
- **Minimal optional headers:** `m3_material_symbols_subset.h` (`m3_dp.h`, `lvgl.h`, `stdbool.h`), `m3_a11y_hooks.h` (`lvgl.h`, `stdint.h`), `m3_dynamic_color_hct.h` (`lvgl.h`), `m3_focus_encoder_nav.h` (`lvgl.h`, `stdbool.h`), `m3_ime_bridge.h` (`lvgl.h`, `stdbool.h`, `stdint.h`), `m3_rtl_layout.h` (`lvgl.h`, `stdbool.h`).
- **Internal/stub headers:** `m3_roboto_fonts.h` (internal to `m3_theme.c`/`m3_type.c`; also `test_core.c`/`test_theme_preserve.c`); `m3_adaptive_window_class.h` (shim → `m3_dp.h`); `m3_visual_diff_baseline.h` (empty contract header; impl in `gallery/png_check.c` + `scripts/visual_diff_baseline.py`).
- **`gallery/` & `tests/`:** `gallery/main.c` uses `m3_core.h` + generated `registry.h`. Tests use `"m3_tpl_<name>.h"` (no `../templates/`). Cross-template test exceptions: `test_overlay_resize.c` (6), `test_rtl_layout.c` (4), `test_ime_bridge.c` (`text_field`).

## Do Not Re-Implement / Reuse

**Existing `core/` helpers:**
- Density/window: `m3_dp.h` (`m3_dp`, `m3_sp`, `m3_window_class`)
- Color/HCT: `m3_color.h` (`m3_colors`, `m3_state_alpha`), `m3_dynamic_color_hct.h` (`m3_hct_palette_from_seed`, `m3_hct_palette_tone`)
- Type/fonts: `m3_type.h` (`m3_type`, `m3_type_apply`), `m3_roboto_fonts.h` (`m3_roboto_font_nearest`, internal)
- Shape/elevation/theme: `m3_shape.h` (`m3_corner_dp`, `m3_lerp`, `m3_shape_morph`), `m3_elevation.h` (`m3_elevation_dp`, `m3_elevation_apply`, `m3_elevation_apply_dp`), `m3_theme.h` (`m3_box`, `m3_theme_install`, `m3_theme_install_preserve`)
- Motion/ripple/focus: `m3_motion.h` (`m3_spring_target`, `m3_spring_step`, `m3_motion_clock`, `m3_motion_is_suspended`, `m3_motion_set_suspended`), `m3_ripple.h` (`m3_ripple_init`, `m3_ripple_press`, `m3_ripple_release`, `m3_ripple_tick`, `m3_focus_ring`)
- Fields/icons: `m3_field.h` (`m3_field_accent`, `m3_field_allow_overflow`, `m3_field_apply_label`, `m3_field_draw`, `m3_field_float_label_y`, `m3_field_notch_from_label`, `m3_field_prefix_color`, `m3_field_rest_label_y`, `m3_field_secure_mask_utf8`, `m3_field_top_room`), `m3_material_symbols_subset.h` (`m3_material_symbol_apply`, `m3_material_symbol_apply_sized`, `m3_material_symbol_apply_in_slot`, `m3_icon_label_row_init`)
- Platform addons: `m3_a11y_hooks.h` (`m3_a11y_publish`), `m3_focus_encoder_nav.h` (`m3_focus_encoder_nav_bind`, `m3_focus_encoder_nav_step`), `m3_ime_bridge.h` (`m3_ime_bridge_open`, `m3_ime_bridge_close`, `m3_ime_bridge_commit`, `m3_ime_bridge_send_key`), `m3_rtl_layout.h` (`m3_rtl_layout_is_rtl`)

**53 existing templates (`templates/enabled.cmake` — `m3_tpl_<name>.{h,c}`):**
- **Actions (8):** `button`, `icon_button`, `toggle_button`, `split_button`, `segmented_button`, `button_group`, `fab`, `fab_menu`
- **Selection & input (14):** `checkbox`, `radio_button`, `switch`, `chip`, `text_field`, `multiline_text_field`, `secure_text_field`, `search_bar`, `scroll_field`, `slider`, `vertical_slider`, `range_slider`, `date_picker`, `time_picker`
- **Content & status (12):** `divider`, `drag_handle`, `badge`, `badged_box`, `card`, `surface`, `list_item`, `segmented_list_item`, `carousel`, `progress`, `loading_indicator`, `pull_to_refresh`
- **Navigation & layout (9):** `top_app_bar`, `bottom_app_bar`, `floating_toolbar`, `navigation_bar`, `navigation_rail`, `navigation_drawer`, `tabs`, `scaffold`, `navigation_suite_scaffold`
- **Overlays & feedback (10):** `menu`, `exposed_dropdown_menu`, `scrim`, `dialog`, `bottom_sheet`, `side_sheet`, `tooltip`, `snackbar`, `snackbar_host`, `swipe_to_dismiss`
- **Sister variants (separate by policy):** `text_field`/`multiline_text_field`/`secure_text_field`; `slider`/`vertical_slider`; `menu`/`exposed_dropdown_menu`. **Largest:** `date_picker.c` (1,108 L), `time_picker.c` (841 L), `exposed_dropdown_menu.c` (711 L), `menu.c` (707 L).

**6 doc-referenced wrapper scripts (keep; do not delete/replace):**
- `scripts/a11y_hooks.sh` → `docs/a11y_hooks.md`
- `scripts/adaptive_window_class.sh` → `docs/adaptive_window_class.md`
- `scripts/dynamic_color_hct.sh` → `docs/dynamic_color_hct.md`
- `scripts/focus_encoder_nav.sh` → `docs/focus_encoder_nav.md`
- `scripts/ime_bridge.sh` → `docs/ime_bridge.md`
- `scripts/rtl_layout.sh` → `docs/rtl_layout.md`

**Policy scope gap:** `check_m3_policy.py` enforces enabled templates, template tests (≥3 `assert`), `enabled.cmake`, and `core/m3_motion.c` spring tokens — **not** other `core/` files, `gallery/`, or the 11 non-template tests (`verify_component.sh --all` does format-check all of them).

## Skip List (Do Not Read)

- `core/m3_roboto_fonts.c` (21,454 L generated bitmaps)
- `core/m3_material_symbols_subset.c` L1–1081 (atlas data; helpers are L1082–1131)
- `screenshots/**/*.png` (binary captures)
- Ignored local dirs: `.runtime/`, `quarantine/`, `queue/`, `tasks/`, `logs/`, `.codegraph-wsl/`, `scripts/__pycache__/`, `build/`
