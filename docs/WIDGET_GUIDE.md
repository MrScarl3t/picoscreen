# Widget and Screen Guide

Status: authoring contract for M1+; implementation starts in M2. Keep current.

## Single-source registries

- `src/ui/widgets.def`: `X(id, title, guard, tier)` — Home tile id, caption,
  default `hw_guard`, and tier. Included by `src/layout/ps_layout.c` (defaults,
  id validation) and `src/ui/screens/ps_home_tiles.c` (captions).
- `src/ui/screens.def`: `X(id, title, symbol, guard, tier)` — screen id,
  navigation label/symbol, guard, tier. Included by `src/ui/ps_shell.c` (nav
  items) and `src/ui/ps_ui.c` (factory table `ps_screen_<id>`).
- `src/config/settings.def`: setting id, key, type, default, bounds, section,
  legacy alias; plus module id, key, legacy section, and default. M1 ships this
  registry and its bounded `picoscreen.cfg` parser.

Add a widget/screen/setting by editing its registry and implementing the
factory; never copy switch tables or boilerplate lists into multiple files.

## Adding a screen or widget

1. Add the registry entry in the matching `.def` file.
2. Implement a factory in `src/ui/` using `m3e_*` primitives only.
3. Bind state through `lv_subject`; no direct backend access or blocking I/O.
4. Add a headless RGB565 snapshot test at affected breakpoints.
5. Update `docs/M3E_CATALOG.md` if a reusable m3e component changed.
6. Run `/check` in WSL.

## Binding rules

- Screens never call `lv_obj_set_style_*` directly; use `m3e_tokens` roles.
- Prefer subject/observer updates over rebuilding objects.
- Keep bounded models and free hidden-screen resources.
- Command controls emit typed intents; they never send network requests.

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

- Registry is the only list source; no duplicated switch tables.
- No raw styles/colors in `src/ui/screens/`.
- 48 px touch targets and 4 px spacing grid.
- All breakpoints: `tiny` (<=360 wide), `compact` (480x320, 532x300),
  `landscape` (800x480), `portrait` (480x800), `square` (720x720), and `large`
  (1024x600). Compact uses the bottom navigation bar and a dense tile row.
- Snapshot or device evidence exists before visual acceptance.
- File <= 300 lines where practical; warnings clean.
