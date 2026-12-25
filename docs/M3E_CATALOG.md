# Material 3 Components Catalog

Status: **implemented** with locked `third_party/m3_factory/` v1.5.0 plus
first-party widgets in `src/ui/widgets/`. The former standalone `libs/m3e/`
library is retired; it no longer exists in the tree.

## Vendored upstream: `third_party/m3_factory/` v1.5.0

- Pinned read-only by `third_party/m3_factory.sha256` and enforced by
  `scripts/check-source-policy.py` and `third_party/m3_factory.sha256`.
- Imported Material 3 Expressive 1.5.0 `core/` and the 53 enabled
  `templates/m3_tpl_*.c` (see `templates/enabled.cmake`).
- `core/`: tokens/theme/color (`m3_theme`, `m3_color`, `m3_dynamic_color_hct`),
  typography/fonts (`m3_type`, `m3_roboto_fonts`), motion (`m3_motion`),
  shape/elevation/field/ripple/dp, symbols subset, accessibility/focus/IME
  bridges, and the adaptive window class/RTL/diff baseline headers.
- `templates/`: button, button/segmented/chip groups, cards, badges, checkbox,
  radio, switch, slider/range/vertical slider, text/secure/multiline fields,
  search/scroll, navigation bar/rail/drawer/scaffold, bottom app bar/top app
  bar/bottom sheet/side sheet, dialog, menu/dropdown, snackbar/host, tooltip,
  progress/loading, carousel, pull-to-refresh/swipe-to-dismiss, date/time
  pickers, drag handle, scrim, surface, fab/fab menu, floating toolbar.
- Upstream fixes go to standalone `m3_factory` as PRs tied to Compose Material
  3 1.5.0, never by editing the vendored tree. Re-vendor with
  `--update-m3-lock` in a dedicated `chore(m3_factory): vendor ...` commit.
- Local divergence is limited to `LOCAL_PATCHES.md`: Montserrat 40/44/48
  fallback guards in `core/m3_roboto_fonts.c` and the minimal PicoScreen target
  build in `CMakeLists.txt`. Fonts stay disabled in
  `third_party/lvgl/lv_conf.h` (~1.57 MiB saved).

## PicoScreen integration layer

| Module | Scope | Public API surface |
| --- | --- | --- |
| `src/ui/ps_ui_m3.{c,h}` | Theme/seed/mode bridge from app model to `m3_factory`; dynamic tokens, scale cap, font-family fallback resolution; role style application wrappers | `ps_ui_m3_init()`, `ps_ui_m3_update()`, `ps_ui_m3_context()`, `ps_ui_m3_tokens_init/retheme/set_seed/set_mode()`, `ps_ui_m3_tokens_font_resolve()`, `ps_ui_m3_apply_bg/fill/fg/outline/shape()`, `ps_ui_m3_shape_radius()`, `ps_ui_m3_space()`, `ps_ui_m3_scale_px()`, `ps_ui_m3_tokens_style_apply_*()`, `ps_ui_m3_label_create()` |
| `src/core/ps_ui_palette.{c,h}` | Pure C11 palette/color math: default seed, exact reference palette roles, sRGB/XYZ helpers, gamut-limited tone generation; no LVGL dependency | `ps_ui_palette_seed()`, `ps_ui_palette_build()`, `ps_ui_color_rgb_split()`, `ps_ui_color_srgb_to_xyz01()`, `ps_ui_color_xyz01_to_linear()` |
| `src/ui/ps_ui_png.{c,h}` | First-party bounded RGB565 -> PNG encoder for deterministic headless snapshots; no external PNG dependency on device | PNG capture helpers used by `test_ui` / host QA. Chunk writers stream with bounded stack/workspace buffers. |
| `src/ui/widgets/ps_ui_button.{c,h}` | First-party button wrapper over `m3_factory` button/button-group/split/hold/floating-toolbar primitives | `ps_ui_m3_button_create()`, `ps_ui_m3_button_set_label()`, `ps_ui_m3_button_set_checked()`, `ps_ui_m3_button_group_create/add()`, `ps_ui_m3_split_button_create()`, `ps_ui_m3_hold_button_create/set_cb()`, `ps_ui_m3_floating_toolbar_create()` |
| `src/ui/widgets/ps_ui_card.{c,h}` | Cards, icon badges, icons, overlay/snackbar/toast composition and nested shadow allowance | `ps_ui_m3_card_create()`, `ps_ui_m3_card_header/body/footer()`, `ps_ui_m3_card_set_title()`, `ps_ui_m3_allow_child_shadows()`, `ps_ui_m3_icon_create()`, `ps_ui_m3_icon_badge_*()`, `ps_ui_m3_overlay_*()`, `ps_ui_m3_snackbar_create()`, `ps_ui_m3_toast_create()` |
| `src/ui/widgets/ps_ui_nav.{c,h}` | Adaptive navigation rail/bar (max 6 items), layout/compact/icon-only modes, selected state | `ps_ui_m3_nav_create()`, `ps_ui_m3_nav_set_layout()`, `ps_ui_m3_nav_set_adaptive()`, `ps_ui_m3_nav_set_selected()`, `ps_ui_m3_nav_set_compact()`, `ps_ui_m3_nav_set_labels_visible()`, `ps_ui_m3_nav_set_icon_only()`, `ps_ui_m3_nav_set_change_cb()`, `ps_ui_m3_nav_refresh()` |
| `src/ui/widgets/ps_ui_inputs.{c,h}` | Safe slider, slider animation, stepper, connected group, chip bar, filter bar, compact keyboard and text-field wrappers | `ps_ui_m3_slider_create()`, `ps_ui_m3_slider_safe_create()`, `ps_ui_m3_slider_animate_to()`, `ps_ui_m3_slider_is_animating()`, `ps_ui_m3_chip_bar_create/add/select()`, `ps_ui_m3_connected_group_create/add/select()`, `ps_ui_m3_filter_bar_create/add()` |
| `src/ui/widgets/ps_ui_modal.{c,h}` | Dialog shell, confirm dialog, overlays, snackbar/toast and modal lifecycle helpers | `ps_ui_m3_dialog_create()`, confirm-dialog/snackbar helpers, `ps_ui_m3_overlay_*()`; shared close and overlay stop helpers in `src/ui/ps_ui_util.h` |
| `src/ui/widgets/ps_ui_viz.{c,h}` | Rolling temperature graph, per-series visibility toggles, rotary temperature dial, series legend and palette roles | `ps_ui_m3_temp_graph_create/push/set_range/set_auto()`, `ps_ui_m3_graph_add_series[_rgb]()`, `ps_ui_m3_graph_set_series_visible()`, `ps_ui_m3_temp_dial_create/set_value/get_value/step()`, `ps_ui_m3_series_legend_create()` |
| `src/ui/widgets/ps_viz_mesh.{c,h}` | 2D isometric bed-mesh projection with bounded cells and vertical exaggeration clamp | `ps_ui_m3_mesh_create/set_point/clear()` |
| `src/ui/widgets/ps_viz_spool.{c,h}` | Three-sector SDF spool ring with active/paused animation gating | `ps_ui_m3_spool_ring_create/set_value/set_color/set_active/set_paused()` |
| `src/ui/widgets/ps_temp_dialog.{c,h}` | Temperature keypad dialog wrapper over modal/button primitives | `ps_ui_m3_temp_dialog_create/set_value/get_value/close()` |

`src/ui/ps_ui_segments.c` and `src/ui/ps_ui_util.c` provide shared segment
selection, indicator/tab transitions, `ps_ui_empty_state()`,
`ps_ui_scrollbar_gutter()`, card/row helpers and overridable timer/motion
behavior. Motion follows `off`/`essential`/`expressive` plus reduced-motion;
timers and animations pause under eco/ultra-eco, dark sleep, AOD, lock, fault
overlay and hidden screens.

## Rules

- `src/ui/` (screens and widgets) uses zero raw `lv_obj_set_style_*` calls and
  zero 6-digit hex literals; style through `ps_ui_m3_*` role tokens. Shrink-only
  legacy caps for `UI_STYLE_LEGACY_CAPS` are empty and enforced by
  `scripts/check-source-policy.py`.
- Modularity is cohesion-based with no fixed line cap and zero mutual C-file
  call pairs. Split growing screens/widgets by cohesion and register through
  `screens.def`, `widgets.def` and `settings.def`.
- Public headers carry a 5-line contract. No per-frame allocation; large
  rasters live in bounded libc buffers freed on `LV_EVENT_DELETE` or one
  process-lifetime workspace.
- Reference palette: default seed `#3B82F6` uses the historical HTML prototype
  dark roles (surface `#0F1218`, surface-low `#151922`, container `#1B202B`,
  container-high `#242A38`, outline `#3A4356`, outline-variant `#2F3747`,
  primary `#93C5FD`, primary-container `#1E3A8A`, error `#DC2626`, warning
  `#F97316`); other seeds derive gamut-limited HCT/HSL tones.
- Localized captions are resolved before passing UTF-8 strings to
  `m3_factory`; the vendored library remains PicoScreen-independent. PicoScreen
  composition stays in `src/ui/` and first-party widgets, never in
  `third_party/m3_factory/`.
- Visual acceptance uses deterministic Dark/Light RGB565 snapshots across
  `480x320`, `532x300`, `800x480`, `1024x600`, `480x800`, `720x720` and 124%
  scale through `test_ui` + `scripts/check-ui-refs.py`; code review alone does
  not establish visual parity.
- Production C files stay warning-clean; run `/check`, and at phase exit
  `/check-release`, including static musl cross-build checks, policy,
  ASan/UBSan and `release_pkg`.
