# M3E Catalog (Material 3 Expressive)

Status: catalog contract for `libs/m3e`; implementation starts in M2. Keep this
file current when a module or public API changes.

`libs/m3e` is standalone: LVGL 9.6 only, no Klipper/Moonraker/filesystem/network
dependency. It ships an SDL2 `gallery` preview and headless RGB565 snapshots.

## Modules

| Module | Scope | Key API surface |
| --- | --- | --- |
| `m3e_tokens` | HCT dynamic seed palettes, dark/light roles, shape/spacing/typography | `m3e_tokens_init(seed)`, role style getters |
| `m3e_motion` | Spatial underdamped and Effects critically damped springs | `m3e_motion_set_policy()`, `m3e_motion_path_spatial/effects` |
| `m3e_button` | Buttons, Button Groups, Split Button, Hold-to-Wobble | `m3e_button_create()`, group/split/hold variants |
| `m3e_card` | Cards, tonal/elevated surfaces | `m3e_card_create()` |
| `m3e_nav` | Navigation rail/bar, tabs, breadcrumbs | `m3e_nav_create()`, selection subject |
| `m3e_progress` | Linear/circular progress, activity indicators | `m3e_progress_create()`, value subject |
| `m3e_modal` | Dialogs, sheets, confirmations | `m3e_modal_open()`, result callback |
| `m3e_inputs` | Sliders, switches, segmented controls, fields, steppers | typed input constructors |
| `m3e_viz` | Graphs, gauges, mesh/plot primitives | bounded-series constructors |

## Rules

- All components use global `lv_style_t` role tokens from `m3e_tokens`.
- Motion policy: `off` (`ultra-eco`), `essential` (`eco`), `expressive`
  (`balanced`-`full`); reduced-motion wins.
- Every component has a headless snapshot test and a gallery entry.
- Public headers carry a 5-line contract. Files stay <= 300 lines where
  practical.
- No printer-specific or PicoScreen-specific symbols in `libs/m3e`.

## Gallery and snapshots

- `gallery` (SDL2, host-only) mirrors the HTML Dev Toolbar for interactive
  review.
- Headless tests render RGB565 frames without SDL2, Xvfb, or a display.
- Evidence: `docs/M3E_CATALOG.md` entries link module, variant, and snapshot
  path once M2 lands.
