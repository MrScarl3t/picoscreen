---
globs:
  - "**/ui/**"
  - "**/libs/m3e/**"
  - "**/layout*"
  - "**/theme*"
keywords:
  - ui
  - lvgl
  - m3e
  - material
  - layout
  - theme
  - screen
  - touch
  - navigation
  - snapshot
  - sdl2
---

# UI rules (LVGL 9.6 / Material 3 Expressive)

Status: UI sources not yet in repo. Confirm the pinned LVGL version and
configuration from CMake/`lv_conf.h` before following specifics.

## Structure and DRY
- `libs/m3e` is standalone: no Klipper, Moonraker, filesystem, or network
  dependency. It must build with its own SDL2 gallery and headless RGB565 tests.
- Screens and app widgets MUST compose `m3e_*` primitives (button, card, nav,
  progress, modal, inputs, viz) and bind through `lv_subject`/`lv_observer`.
- No raw `lv_obj_set_style_*`, duplicated colors, or copied layout constants in
  `src/ui/screens/`. App-specific overrides require a documented reason and a
  shared token.
- One component per `.c`/`.h` pair. Public headers carry a 5-line contract:
  purpose, ownership, thread/reentrancy, allocation/lifetime, related module.
- Keep `.c` files <= 300 lines where practical. Register list-driven widgets,
  screens, and settings in `widgets.def`, `screens.def`, and `settings.def`;
  never copy registry boilerplate across files.

## m3e modules
`m3e_tokens` (HCT palettes + shape/spacing), `m3e_motion` (Spatial/Effects
springs), `m3e_button` (groups, split button, hold-to-wobble), `m3e_card`,
`m3e_nav`, `m3e_progress`, `m3e_modal`, `m3e_inputs`, `m3e_viz`.

## Material 3 Expressive
- `m3e_tokens` generates HCT dynamic-seed palettes and updates global
  `lv_style_t` role tokens for dark/light; verify contrast.
- `m3e_motion` implements underdamped Spatial and critically damped Effects
  springs as custom `lv_anim_path_cb_t` curves.
- Motion is `off` in `ultra-eco`, `essential` in `eco`, and `expressive` in
  `balanced`-`full`; reduced-motion overrides expressive settings.

## Touch and layout
- Minimum touch target: 48 px. Spacing on a 4 px grid.
- Use proportional constraints, not absolute positioning, for responsive layouts.
- Test `480x320`, `532x300`, `800x480`, `1024x600`, `480x800`, and `720x720`.
- Discover framebuffer, evdev touch, and backlight at runtime; persist and apply
  5-point touch calibration and rotation.
- `layout.toml` drives move/swap/toggle/resize through the safe `hw_guard` AST.
  Invalid guards fail closed. Preserve `picoscreen.cfg` compatibility.

## Performance (low-resource device)
- LVGL 9.6: `LV_COLOR_DEPTH 16` RGB565, 1/10-screen partial draw buffer,
  `LV_USE_LINUX_FBDEV`, and `LV_USE_EVDEV`.
- Disable FreeType. Use pre-baked, subsetted bitmap fonts and alpha-8 icons
  selected per tier.
- No per-frame allocation. Reuse LVGL objects and update subjects instead of
  rebuilding screens/lists. Bound caches and stop work for hidden modules.
- Production has no X11/Wayland/SDL2 dependency. SDL2 is host-simulator-only.

## Visual acceptance (UI milestones)
- Capture HTML reference screenshots from
  `docs/reference/html/PicoScreen_V1_Pre20_simple_temp-v2.html` into
  `docs/reference/screenshots/` before implementing a visual milestone.
- A UI milestone closes only after side-by-side reference screenshot vs LVGL
  RGB565 diff review at every claimed breakpoint and mode.
- Never claim visual parity from code inspection alone.

## Fast UI check loop (WSL)
- Configure/build only the affected CMake target where possible; see `wsl-build.md`.
- Run `libs/m3e` gallery and headless RGB565 snapshot tests with deterministic
  state; read only failing snapshot names before inspecting images.
- Use the SDL2 desktop simulator and HTML Dev Toolbar for interactive host checks.
- Do not run the printer or deployment to preview UI.
- Do not claim visual acceptance without an inspected snapshot or device render.
