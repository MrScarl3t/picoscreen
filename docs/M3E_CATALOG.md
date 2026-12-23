# M3E Catalog (Material 3 Expressive)

Status: **implemented in M2b** (reference-parity palette and compact metrics). `libs/m3e` is standalone: LVGL 9.6 only, with no
Klipper/Moonraker/filesystem/network dependency. It ships an SDL2 `gallery`
preview and a headless RGB565 -> PNG dumper.

Build standalone (requires SDL2 only for `m3e_gallery`):

```sh
source ~/.local/bin/picoscreen-sdl2-env
cmake -S libs/m3e -B "$HOME/.cache/picoscreen-m3e-build" -G Ninja
cmake --build "$HOME/.cache/picoscreen-m3e-build" --parallel
```

When embedded from the root build, `M3E_BUILD_GALLERY` and `M3E_BUILD_DUMPER`
are forced OFF so the application never depends on SDL2.

Transparent preview wrappers use the surface container high role for contrast
against the surrounding card. The active print preview fades the thumbnail or
fallback cube at zero progress, then uses a rounded tonal shade and a primary
line while revealing layers.

PicoScreen resolves translated captions before passing them to m3e primitives.
The standalone library accepts ordinary UTF-8 strings and remains independent
of PicoScreen's language catalogs.

## Modules

| Module | Scope | Public API surface |
| --- | --- | --- |
| `m3e_tokens` | Seed -> dark/light tonal roles through the reference HSL tone curve (`m3e_palette`), WCAG contrast checks, text roles (`MICRO` 10 px, `CAPTION` 12 px, `LABEL`, `BODY`, `TITLE`, `HEADLINE`), shape radii `0/4/8/12/16/20/28/full`, compact card/modal radii (12/18 vs 16/22), 4 px spacing grid, single live-retheme `lv_style_t` table, fill-only shared token styles and role-surface binding | `m3e_tokens_init()`, `m3e_tokens_retheme()`, `m3e_tokens_set_seed()`, `m3e_tokens_set_mode()`, `m3e_tokens_set_compact()`, `m3e_color()`/`m3e_color_hex()`, `m3e_role_contrast()`, `m3e_bg_style()`/`m3e_fg_style()`/`m3e_outline_style()`/`m3e_shape_style()`/`m3e_text_style()`, `m3e_shape_radius()`, `m3e_shape_card_radius()`, `m3e_shape_modal_radius()`, `m3e_space()`, `m3e_style_apply_*()`, `m3e_style_apply_fill()`, `m3e_label_create()` |
| `m3e_motion` | Spatial (underdamped) and Effects (critically damped) spring paths interpolating LVGL animation values; `off`/`essential`/`expressive` policies; speed multiplier | `m3e_motion_set_mode()`, `m3e_motion_mode()`, `m3e_motion_set_speed()/get_speed()`, `m3e_motion_path(M3E_SPRING_SPATIAL\|M3E_SPRING_EFFECTS)`, `m3e_motion_duration()` |
| `m3e_button` | Filled, Tonal, Outlined, Text, Danger/E-Stop variants; corner transitions, split button, hold-to-confirm, FloatingToolbar and FAB | `m3e_button_create(parent,label,variant)`, `m3e_button_set_label()`, `m3e_button_set_checked()/get_checked()`, `m3e_button_group_create()/add()`, `m3e_split_button_create()`, `m3e_hold_button_create()`, `m3e_hold_button_set_cb()`, `m3e_floating_toolbar_create()` |
| `m3e_card` | Borderless tonal Standard and Elevated surfaces, 1 px Outlined variant, header/body/footer slots, 18/22 dp corners, nested shadow allowance | `m3e_card_create(parent,variant)`, `m3e_card_header()`, `m3e_card_body()`, `m3e_card_footer()`, `m3e_card_set_title()`, `m3e_allow_child_shadows()` |
| `m3e_nav` | Adaptive rail/bar (max 6 items), borderless selected pill behind the icon, optional label, selection subject, change callback | `m3e_nav_create(parent,items,count)`, `m3e_nav_set_layout()`, `m3e_nav_layout()`, `m3e_nav_set_adaptive()`, `m3e_nav_set_compact(nav,labels_visible)`, `m3e_nav_set_icon_only()`, `m3e_nav_set_selected()/selected()`, `m3e_nav_refresh()`, `m3e_nav_set_change_cb()` |
| `m3e_icon_badge` | Tonal icon badge: 26-32 px squircle/circle in `PRIMARY_CONTAINER` with `ON_PRIMARY_CONTAINER` glyph, RGB swatch, or custom icon; never clickable, bubbles events to the card | `m3e_icon_badge_create()`, `m3e_icon_badge_glyph()`, `m3e_icon_badge_icon()`, `m3e_icon_badge_swatch()`, `m3e_icon_badge_set_shape()` |
| `m3e_icon` | Monochrome 24-grid vector icons including printer, pulse, info, lock and chamber | `m3e_icon_create(parent,id,size,role)` |
| `m3e_progress` | Circular ring, flat linear bar, and wavy progress with a flat fallback | `m3e_ring_create()`, `m3e_ring_set_value()/value()`, `m3e_ring_bind_value()`, `m3e_bar_create()`, `m3e_bar_set_value()/value()`, `m3e_wavy_progress_create()/bind_value()/set_value()/set_paused()` |
| `m3e_modal` | Dialog shell with a viewport scrim, circular 32 dp tonal close button and horizontal footer, confirm dialog, Snackbar, standalone temperature keypad | `m3e_modal_create()`, `m3e_modal_set_width()`, `m3e_modal_set_title()`, `m3e_modal_body()/footer()`, `m3e_modal_close()`, `m3e_confirm_dialog()`, `m3e_snackbar_create()`, `m3e_toast_create()`, `m3e_modal_set_compact()`, `m3e_temp_dialog_create()`, `m3e_temp_dialog_set_value()/get_value()/close()` |
| `m3e_inputs` | Safe slider, stepper, connected group, filter bar, compact keyboard | `m3e_slider_create()`, `m3e_slider_set_value()/get_value()`, `m3e_stepper_create()`, `m3e_stepper_set_value()/set_step()`, `m3e_chip_bar_create()/add()/select()`, `m3e_keyboard_create()`, `m3e_slider_safe_create()/animate_to()/is_animating()`, `m3e_connected_group_create()/add()/select()`, `m3e_filter_bar_create()/add()` |
| `m3e_viz` | 128-point rolling temperature graph with dashed grid lines and left-gutter degree labels (fixed 20-230 C by default, optional range/auto), palette or exact-RGB series with per-series visibility toggles, rotary temperature dial, 2D iso bed mesh, three-sector SDF spool and series legend | `m3e_temp_graph_create()`, `m3e_temp_graph_push()`, `m3e_graph_add_series()`, `m3e_graph_add_series_rgb()`, `m3e_graph_set_series_visible()`, `m3e_graph_visible_count()`, `m3e_series_rgb()`, `m3e_temp_graph_set_range()`, `m3e_temp_graph_set_auto()`, `m3e_temp_dial_create()/set_value()/set_range()/step()`, `m3e_mesh_create()`, `m3e_mesh_set_point()/clear()`, `m3e_spool_ring_create()`, `m3e_spool_ring_set_value()/set_color()/set_active()/set_paused()`, `m3e_series_legend_create()` |

## Rules

- Print Statistics uses a tonal card for live job metrics, a linear wavy
  progress indicator, and an outlined card for recent print history.
- The default palette uses the historical HTML prototype's role values.
  Seeds other than `#3B82F6` follow `hexToHsl` + chroma-clamped HSL tones; the
  `#3B82F6` dark theme applies the exact reference table from
  `ps_ui`/`m3e_palette` (surface `#0F1218`, surface-low `#151922`, container
  `#1B202B`, container-high `#242A38`, outline `#3A4356`, outline-variant
  `#2F3747`, primary `#93C5FD`, primary-container `#1E3A8A`, error `#DC2626`,
  warning `#F97316`), not a generic HCT seed.
- All components use global `lv_style_t` role tokens from `m3e_tokens`; no raw
  `lv_obj_set_style_*` colour/layout duplication in app screens. Fill-only role
  surfaces use `m3e_style_apply_fill()`; role surfaces rebind and fully refresh
  on theme/seed changes.
  Background, foreground and outline role helpers replace prior styles of the
  same family so repeated live updates keep style storage bounded.
- Motion policy: `off` (`ultra-eco`), `essential` (`eco`), `expressive`
  (`balanced`-`full`); reduced-motion wins. The overlay facade can pause
  decorative animation independently of the interaction motion mode.
- Snackbars use opaque inverse colors tinted with the current seed and slide on
  the Y axis. Their dismissal timers belong to the widget and are released when
  its parent is deleted. Light mode uses warm amber for the warning role.
- For nested elevation, call `m3e_allow_child_shadows()` on each clipping
  container that needs additional draw extent.
- The isometric mesh limits vertical exaggeration when steep rises would fold
  projected cells. The color ramp still uses the measured height range.
- Public headers carry a 5-line contract. `.c` files stay <= 300 lines where
  practical, with a source policy check for the production library. Hold
  behavior for the temperature dialog lives in `m3e_modal_temp_hold.c`;
  graph range calculation lives in `m3e_viz_graph_range.c`.
- No printer-specific or PicoScreen-specific symbols in `libs/m3e`.

## M14.5 app-side shared UI

- The compact HSL Custom Seed Color modal (hue/sat/light sliders, live
  swatch/hex, Apply retheme + persist, Cancel) composes `m3e_modal`,
  `m3e_slider`, `m3e_button`, and `m3e_tokens` role surfaces. It is shared app
  UI in `src/ui/screens/ps_modal_color.c`, not part of standalone `libs/m3e`.
  The seed and spool colour pickers use `m3e_hsl_to_rgb()` from `m3e_tokens`
  for shared HSL conversion.
- `ps_text_keyboard` is the shared full alphanumeric/symbol touch keyboard used
  by Network and Printers modals; it composes `m3e_button` and `m3e_tokens`
  without raw styles or hex literals.
- Display & Theme and Wizard Step4 expose the 7th rainbow seed pill beside the
  standard seed presets; selecting it opens the Custom Seed Color modal.

## M18 notes

- No new `libs/m3e` module was added for M18.2 touch calibration; the app-side
  `ps_calibration` overlay composes `m3e_tokens` shared role styles and
  `m3e_button` directly.
- Dead `m3e_hct.c`/`.h` were removed in M18.3; the table above lists the only
  remaining modules.

## M19 notes

- No new `libs/m3e` module was added for M19. The camera modal
  (`ps_modal_camera`), filament dryer modal (`ps_modal_dryer`), Spools dryer
  action (`ps_spools_dryer`), Print USB tab (`ps_print_usb`), and USB hot-plug
  banner (`ps_usb_banner`) are app-side UI in `src/ui/`; they compose
  `m3e_modal`, `m3e_button`, `m3e_card`, and `m3e_tokens` role surfaces without
  raw styles or hex literals.
- The shell uses the Snackbar without automatic dismissal while waiting
  for Klipper. After 30 seconds it replaces the notice with a timed Snackbar
  whose Recovery action opens Reliability & Recovery.
- M19 optional UI: the Home Camera button uses `PS_MODULE_CAMERA` and is
  available on a live Moonraker connection or with `PS_CAP_CAMERA`. The Camera
  modal uses a tonal button to cycle through sources. Dryer controls require
  `PS_CAP_DRYER`. The Print USB
  tab appears only while a USB mount is present. Missing capabilities render
  honest unavailable toasts/states instead of fake controls.
- Chamber UI was audited and already used the existing gated temperature tile
  and `Chm` temperature-dialog pill; no new m3e API was required.
- USB discovery/lists and TLS/HTTPS belong to `platform`/`app`/`net`; they do
  not add dependencies to standalone `libs/m3e`.

The Software Updates screen uses the shared M3E component rows for
Moonraker-managed PicoScreen and other managed components. PicoScreen appears
once and displays the running binary's installed version. A note below the
Components heading explains the Stable channel when Beta or Nightly is selected.

## Gallery and snapshots

- `m3e_gallery` (SDL2, host-only): interactive 800x480 preview, 4 pages
  (`controls`, `data`, `overlays`, `confirm`), keys `Right`/`Space`/`Left` page,
  `T` toggles theme, `Esc` quits.
- `m3e_dump`: headless RGB565 -> PNG dumper, no display/Xvfb needed.
- Historical gallery captures are in Git at `05f1d3b`:
  `controls|data|overlays|confirm` x `dark|light`, 800x480 RGB565.

```sh
source ~/.local/bin/picoscreen-sdl2-env
cmake -S libs/m3e -B "$HOME/.cache/picoscreen-m3e-build" -G Ninja
cmake --build "$HOME/.cache/picoscreen-m3e-build" --parallel
"$HOME/.cache/picoscreen-m3e-build/m3e_dump" .local/m3e-gallery
```

Visual acceptance for M2b compares LVGL RGB565 renders against the HTML
reference PNGs at 480x320, 532x300, 800x480, 480x800, and 720x720.

## Compact screen controls

- Print file options share the available track width. The modal separates
  confirmed deletion from the print and queue footer controls.
- Spools uses a connected Toolheads/Spoolman selector and a fixed-slot tool filter.
  The spool ring animates only for a visible active Toolheads slot with Full
  motion enabled. Thumbnails use an elevated tonal backing to keep dark previews
  visible. The spool editor uses a viewport-width modal with compact material and
  filament controls. The remaining slider shares its numeric input row when the
  available width permits.
- Terminal log actions share the firmware badge row, and Active Print uses
  a tonal status chip when controls are locked.
- Display Motion uses Off, Essential, Full in ascending order. The Condensed
  font option uses compact bundled Montserrat metrics at the current display scale.
- Connected ButtonGroups draw a moving active indicator when the motion budget
  permits animation. Selection and child indices remain immediate. Compact panels
  show the hue control and reveal saturation and lightness through Color details.

## Display scaling

Text roles and explicit Montserrat sizes resolve to the nearest bundled face at the panel scale. Shared button minimum sizes, padding and touch extensions use the same scale. The PicoScreen viewport cap can reduce token scale to 78% on short panels. Use `m3e_panel_dp()` to convert a measured display extent into reference units.

Confirmations with owned callback data use `m3e_confirm_dialog_owned`. The
release callback runs after acceptance or when the dialog is dismissed.
