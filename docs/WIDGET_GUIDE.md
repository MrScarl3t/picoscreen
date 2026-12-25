# Widget and Screen Guide

Status: authoring contract for M1+; implementation starts in M2. Keep current.

## Single-source registries

- `src/ui/widgets.def`: `X(id, title, guard, tier)` — Home tile id, caption,
  default `hw_guard`, and tier. Included by `src/layout/ps_layout.c` (defaults,
  id validation) and `src/ui/screens/ps_home_tiles.c` (captions).
- `src/ui/screens.def`: `X(id, icon, title, symbol, guard, tier)` — screen id,
  nav icon (`ps_ui_m3_icon_id_t`), navigation label/fallback symbol, guard, tier.
  Included by `src/ui/ps_shell.c` (nav items), `src/ui/ps_ui_nav.c` (factory table
  `ps_screen_<id>`), and `src/ui/screens_ids.h` (`PS_SCREEN_ID_*` enum). Screen
  order is Home, Spools, Print, Console, System; Spools is tier-gated at 3.
  The shared screen eligibility check evaluates registry guards and tiers for
  navigation and direct screen requests in `ps_ui_state.c`. Spools remains available at supported
  tiers even when MMU and Spoolman capabilities are absent.
- `src/config/settings.def`: setting id, key, type, default, bounds, section,
  legacy alias; plus module id, key, legacy section, and default. M1 ships this
  registry and its bounded `picoscreen.cfg` parser.

Add a widget/screen/setting by editing its registry and implementing the
factory; never copy switch tables or boilerplate lists into multiple files.

## Adding a screen or widget

1. Add the registry entry in the matching `.def` file.
2. Implement a factory in `src/ui/` using `ps_ui_m3_*` primitives and
   `src/ui/widgets/` (composing locked `third_party/m3_factory/`) only.
3. Bind state through `lv_subject`; no direct backend access or blocking I/O.
4. Add a headless RGB565 snapshot test at affected breakpoints.
5. Update `docs/M3E_CATALOG.md` if a reusable first-party widget or m3_factory boundary changed.
6. Run `/check` in WSL.

The Home tile grid builds its widgets in `ps_home_tiles.c`.
`ps_home_tiles_bind.c` binds live values and status to those widgets.

Use `PS_UI_TR(key)` for localized captions and buttons. Add the key to
all five JSON catalogs as described in [I18N.md](I18N.md).

## Tonal badges and segments

- Let two-line queue and history cards size to their contents. Use
  `ps_ui_pad` to remove gaps around unused slots and `ps_ui_scrollbar_gutter`
  on the list to keep the scrollbar clear of status chips.

- Cards and tiles lead with `ps_ui_m3_icon_badge_*` (26-32 px tonal squircle); the
  badge is never clickable and bubbles events so the whole card stays the hit
  target. Bind clicks with `bind_clickable_tree()` in tiles.
- Standard cards use `SURFACE_CONTAINER` with 8 dp compact or 12 dp regular
  padding. Use the Outlined variant where the card needs an explicit boundary.
- Keep action and tab groups in flex rows that can wrap on narrow displays.
  Give live values and badges their own space inside the card header.
- Segmented controls are one `ps_ui_m3_chip_bar`/`ps_ui_segment` shell on
  `SURFACE_LOW` with a 1 px `OUTLINE_VARIANT` hairline and a
  `PRIMARY_CONTAINER` active chip; never border the active chip. For tab
  changes, call `ps_ui_segment_select()` with the previous and new indices
  and `ps_ui_tab_transition()` on the newly visible content. The indicator
  slides and content fades only when the model enables motion; the duration
  follows the configured motion speed.
- Compact buttons cap at 30 px. `ps_ui_text_font(button, ...)` does not reach an
  `ps_ui_m3_button` label; target
  `lv_obj_get_child(button, 0)` instead. The bundled Montserrat has no U+00B7,
  so separators use U+2022 (`•`).

## Binding rules

The Active Print card binds its wavy indicator to the job progress subject.
The card body owns the toolbar and paired action button.

The active Print preview reads the existing layer, layer count, and progress
subjects. In Full motion it dims the silhouette before the first layer, then
shades the section above the current layer and draws a pulsing highlight at
that boundary. It uses the cached thumbnail or the standard cube. The preview
owns a UI timer that stops with the screen
and pauses when the display enters dark sleep.

- Screens never call `lv_obj_set_style_*` directly or use raw hex literals;
  use `ps_ui_m3` role tokens.
  Text uses `ps_ui_m3_label_create` with `ps_ui_m3_text_role_t` roles
  (`MICRO`/`CAPTION`/`LABEL`/`BODY`/`TITLE`); do not hardcode fonts in screens.
- Use `ps_ui_m3_allow_child_shadows()` on containers that enclose elevated children
  and need an expanded clip region. Keep padding symmetric.
- Use `ps_ui_toast_show()` for timed command feedback. The Snackbar owns its
  dismissal timer and slides on expressive and essential motion settings.
  Connection notices come from the shell. Their 30-second wait spans link
  retries, and the firmware shutdown banner takes priority.
- Use the shared `ps_ui_card_std()`, `ps_ui_tab_bar()`, `ps_ui_toolbar_row()`,
  `ps_ui_section_header()`, `ps_ui_kv_row()`, `ps_ui_action_button()`, and
  `ps_ui_stat_bar_row()` layout helpers. Use `ps_ui_card_inset()` for shared
  compact profiles and the Print media card factory for computed file grids.
  Use `ps_ui_surface_box()` for passive surfaces and `ps_ui_action_button()`
  for pressable controls.
- `ps_ui_m3_slider_safe_create()` returns the slider inside its padded touch wrapper.
  Bind or listen on the slider. Use `ps_ui_m3_slider_animate_to()` for preset changes
  and `ps_ui_m3_slider_is_animating()` to defer rebuilds until the glide completes.
  Use `LV_EVENT_VALUE_CHANGED` for live previews and `LV_EVENT_READY` to submit
  a completed pointer change.
- Prefer subject/observer updates over rebuilding objects. Bind values such as
  temperatures, progress, layer/ETA, fan and light percentages through
  `ps_subj_*`; never poll the model from a draw callback.
- Keep bounded models and free hidden-screen resources. The Home graph reads the
  persistent `ps_ui_temp_history()` once per second; do not rebuild history on
  screen changes.
- Command controls emit typed intents via `ps_ui_intent_submit`; they never send
  network requests. A control that cannot work in the current state must be
  visibly disabled with a reason, never a fake-success toast.
- Compose screens from the split modules (`ps_home_graph`, `ps_home_library`,
  `ps_print_files`/`ps_print_active`, `ps_console_tune`/
  `ps_console_autocomplete`/`ps_console_calibrate`/`ps_console_mesh`/
  `ps_console_keyboard`, `ps_system_pages`, `ps_system_network`,
  `ps_system_printers`, `ps_system_recovery`, `ps_system_utility`,
  `ps_modals_actions`, `ps_modal_color`, `ps_text_keyboard`, `ps_calibration`)
  to keep cohesion high and avoid growing one screen file (no fixed line cap; zero mutual C-file call pairs).
- System controls persist settings through `ps_ui_notify_setting()` (live
  hardware/settings apply + debounced config save) and app-hosted commands
  through `ps_ui_request_action()`; never touch config or printer files from a
  screen. Event History renders the canonical bounded `ps_ui_events` ring.
  Network config uses `ps_ui_cfg_get()`/`ps_ui_cfg_set()` with `"section.key"`
  keys; Printers uses the app-hosted profile store and Switch action.

## Print Statistics

Open **Stats** from the active print controls or the print queue. The upper
card shows job state, progress, elapsed and remaining time, and filament length
when reported. Recent history below shows completed and total jobs, success
rate, total and average duration, and filament mass.

## M14.5 shared UI additions

- Theme/color: `ps_ui_m3_style_apply_fill()` applies fill-only shared token styles;
  role surfaces rebind and fully refresh on theme/seed changes. Display & Theme
  and Wizard Step4 add a 7th rainbow seed pill opening the shared compact HSL
  Custom Seed Color modal (hue/sat/light sliders, live swatch/hex; Apply
  rethemes and requests SAVE_CONFIG; Cancel discards).
- Scroll: `ps_ui` recursively captures/restores nested vertical scroll offsets
  on same-screen refresh; page rebuilds should preserve the user's scroll
  position without manual screen-specific offsets.
- Keyboard: `ps_text_keyboard(parent, textarea)` is the shared full
  alphanumeric/symbol touch keyboard (shift toggle, 123#/ABC pages, space,
  backspace, cursor-last) used by Console, Network, and Printers modals.
  `ps_console_keyboard` remains the legacy G-code macro keyboard module.
- Coverage: WiFi command/parser offline tests are in `tests/test_net_wifi.c`.
- WiFi/network: System -> Network reads cached `ps_wifi_status_read()` status
  without forking on rebuilds; explicit Refresh/Scan/Disconnect/Connect refresh
  the cache. It shows real `wpa_cli`/`ip` state, bounded scan/connect/disconnect,
  DHCP/Static + DNS config via cfg_io, and explicit unavailable notices.
- Printers: System -> Printers lists up to 8 `printers.cfg` profiles with
  Active badge, add/edit/rename, delete confirmation + last-printer guard, and
  Switch; switching reconfigures the live session without a binary restart and
  persists `moonraker_url`.
- Coverage: all screens stay cohesive (no fixed line cap; zero mutual C-file call
  pairs) with zero raw `lv_obj_set_style_*` and zero 6-digit hex literals.

## M17 Console tune & calibrate additions

- `ps_console_tune` binds live `ps_subj_pa`/`ps_subj_accel`/`ps_subj_velocity`
  with -/+ G-code steppers (`SET_PRESSURE_ADVANCE`, `SET_VELOCITY_LIMIT`).
  The Calibrate PID/MPC pane owns Kalico feedforward presets and shows a tool
  selector on multi-tool configurations.
- `ps_console_autocomplete` reserves a permanent 30 px row above the input
  (never collapses/hides) and fills it with up to 5 case-insensitive prefix
  suggestion chips; tapping completes into the textarea and clears chips.
- `ps_console_mesh` renders the real validated `bed_mesh.probed_matrix` up to
  9x9 with profile label, Load (`BED_MESH_PROFILE LOAD`), Clear
  (`BED_MESH_CLEAR`), and Probe actions; empty state when no mesh exists.

- Terminal Send checks both the input and link state. Clear and Auto-scroll
  are local controls. The Macros pane filters collections with more than
  six entries and confirms macros that calibrate, restart, shut down, or home.
- Calibrate actions observe link and print state so their enabled state follows
  the printer without waiting for navigation.

## M18 touch calibration additions

- `ps_calibration.h/.c` is the 5-point full-screen calibration overlay on
  `ps_ui_layer()`; targets are TL, TR, BR, BL, center at 15%/85% margins plus
  center. Logical targets map through model rotation 0/90/180/270 to unrotated
  physical coordinates; `ps_calibration_feed()` samples on press edge and fits
  raw `min_x`/`max_x`/`min_y`/`max_y` by least-squares with span validation.
- Valid calibration writes `touch.min_x`/`max_x`/`min_y`/`max_y` via
  `ps_ui_cfg_set()` in order and requests `PS_UI_ACTION_SAVE_CONFIG`, shows the
  `Touch calibration saved` toast, and closes; errors keep retry or close with
  an error toast. Cancel and root delete clear static state for safe
  `lv_obj_clean(lv_layer_top())`.
- Display & Theme adds a `Touch` heading and `Calibrate touch` action that
  opens `ps_calibration_open()`; the overlay uses `ps_ui_m3` role styles and
  `ps_ui_m3_button` without adding a vendored module.
- Coverage: offline CTest targets now include `http_async`, `spools_net`, and
  `updates_net`; screen rules remain cohesive with zero mutual C-file call pairs, zero raw
  `lv_obj_set_style_*`, and zero 6-digit hex literals.

## M19 optional hardware and capability-gated UI

- Optional features check both capability flags and module enables, then show
  an honest unavailable toast/state when absent. The reference printer lacks
  chamber, camera, USB, dryer, and AFC support, so none of these controls may
  assume hardware is present.
- Camera: the Home Camera action opens `ps_modal_camera` with
  `PS_MODULE_CAMERA` enabled and a live Moonraker connection or camera
  capability. It selects the first source that provides a snapshot or stream
  frame and shows a short status if none respond. Next camera cycles through
  sources. Refresh requests another preview from the selected camera. The modal
  also provides
  Zoom 1x/2x/4x/8x, Rotate/Flip/Mirror toggles, Timelapse On/Off,
  Capture frame/Reset frames, and Close. Closing the dialog releases the
  preview and aborts any in-flight camera request.
- Filament dryer: `ps_spools_dryer` adds a compact Spools toolbar
  `Dryer`/`Drying <temp>C` action only with `PS_CAP_DRYER`.
  `ps_modal_dryer` offers PLA 45C/4h, PETG-TPU 55C/6h, ABS-ASA 65C/6h, and
  PA-PC 75C/8h presets; Start submits bounded
  `DRYER_START TEMP=<C> DURATION=<minutes>` gcode and Stop submits
  `DRYER_STOP`. Drying state persists across modal reopen until reset/stop.
- USB: Print shows a third `USB` tab only while `usb_present` is true and falls
  back to Files when absent. The USB page shows mount, filenames, and Print
  actions or `No files on USB drive`/`USB drive disconnected`. A 5 s
  layout-reserved shell strip banner appears above the page on insertion (and
  re-attaches across shell rebuilds); tapping it opens Print -> USB.
- Chamber: existing Home `CHAMBER` tile and temperature-dialog `Chm` pill are
  `PS_CAP_CHAMBER` gated; without the cap the tile becomes `MOTORS` and the
  `Chm` pill is omitted.
- TLS/HTTPS is transport-only (`src/net`, tier-gated `pro`/`full`, mbedTLS
  optional); WebSocket remains plaintext-only and rejects WSS explicitly.
  UI code must not probe transport state directly.
- Coverage: `test_ui` snapshots include `m19-camera`, `m19-dryer`,
  `m19-dryer-spools`, `m19-usb`, `m19-usb-empty`, `m19-chamber`, and
  `m19-chamber-modal`, plus assertions for unavailable/fallback paths. The
  21-test host suite also covers AFC/MMU `SELECT_TOOL`, chamber parsing,
  camera/dryer capabilities, TLS gating, and USB mount/list sync.

### Software Updates rows

The Software Updates screen renders one PicoScreen row. A detected Moonraker
component supplies the Stable update action across channel selections. The
installed version comes from the running executable. The native updater
supplies the row when no managed component is available.

## Public header contract (5 lines)

Every public `.h` starts with:

```
Purpose: one line.
Ownership: who creates/destroys it.
Threading: poll-loop affinity/reentrancy.
Lifetime: allocation and buffer rules.
Related: module or catalog entry.
```

## Review checklist

- Use `ps_ui_empty_state()` for empty content labels, `ps_modal_close_cb()`
  for shared close callbacks, and `ps_overlay_create_root()` /
  `ps_overlay_stop_timer()` for overlay lifecycle helpers.
- Registry is the only list source; no duplicated switch tables.
- No raw styles/colors in `src/ui/screens/`.
- 48 px touch targets and 4 px spacing grid.
- Breakpoints follow the reference: `compact` only when width <= 480 and
  height <= 320 (112 px quick/library cards, 44 px icon-only rail, 2x4 tiles);
  `tiny` when `min(w,h) <= 360` (hide nav labels, icon-only quick row);
  `short-landscape` when `w > h`, `h <= 480`, `w <= 640` (28% top row);
  otherwise landscape/portrait/square use the 74 px rail with 24 px icons and
  optional 10 px labels. 532x300 is landscape+tiny, not compact.
- E-STOP is always a full-width red block with the power glyph and visible
  `E-STOP` label; it is never reduced to an unlabeled round icon.
- Snapshot or device evidence exists before visual acceptance.
- Graph legends are individual toggles: each visible series label toggles only
  its own line (`ps_ui_m3_graph_set_series_visible()`) and has horizontal padding
  around the temperature label. Series colors come from
  `ps_ui_m3_graph_add_series()` roles or `ps_ui_palette`, never hex literals in screens.
- Temperature dials use `ps_ui_m3_temp_dial_*` inside a dialog; the dial is the
  single source of truth and presets/steps mutate it, Apply submits the value.
- Theme/seed changes refresh role surfaces; fill-only surfaces use
  `ps_ui_m3_style_apply_fill()`. WiFi status must stay cached during rebuilds; never
  fork `wpa_cli`/`ip` from a page builder.
- Run `PS_UI_RENDER_DIR=<dir> test_ui` then
  `PS_UI_RENDER_DIR=<dir> python3 scripts/check-ui-refs.py` before claiming
  visual parity; the checker enforces palette, bounds, modal, and source rules.
- Production C files follow cohesion-based modularity (no fixed line cap; zero
  mutual C-file call pairs) and warnings stay clean. Run
  `python3 scripts/check-source-policy.py` to check cohesion, contracts, zero raw
  style/hex rules, and banned functions before review.

## Sizing widgets

Pass reference-size Montserrat faces to the font resolver once. Use scaled pixel metrics for fixed control dimensions and percentages for a share of the available content width. Compare layout thresholds in reference units and keep measured viewport geometry in pixels. Keep font and control sizing on the shared token scale so the viewport cap applies consistently. For a card grid with a vertical scrollbar, reserve its gutter before measuring the content width.

For ordered settings, place Off or the minimum on the left and On or the maximum on the right. Keep persisted configuration values stable through the selection callback. Both auto-sleep selectors share the same seven timeout presets in seconds.

Setting headings can show a localized description through the existing toast layer
on a long press. Attach the event to the heading and keep the existing control's
hold-to-reset behavior available.

The spool editor fits its material choices, color grid, group, remaining amount
and action footer without vertical scrolling at 532x300, 800x480 and 1024x600,
including 800x480 at 124% scale. Use the viewport width and scaled spacing to
reflow controls. The headless UI test checks the expanded material choices too.

The Spoolman item dialog can set the active spool. The inventory card shows
`ACT` for that spool and keeps its ring still. Toolheads shows `ACT` on a
loaded slot whose spool assignment matches the active spool. A direct
single-tool connection uses the active spool for T0 when lane data is absent.
Lane-specific assignments require a backend operation that takes a lane.
