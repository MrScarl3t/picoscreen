# PicoScreen Architecture

Status: target architecture for M1+; sources not yet in repo. Keep current at
every milestone.

## Module graph

```
app  -> ui   -> m3e
app  -> ui   -> core
app  -> net  -> core
app  -> hal  -> core
tools/probe -> net
```

`libs/m3e` is standalone and depends only on LVGL 9.6. It has no printer,
filesystem, or network knowledge.

## Ownership and data flow

- `src/app` owns the single-threaded `poll()` loop, timers, LVGL tick, and the
  Moonraker session. All descriptors and queues are bounded.
- `src/net` publishes immutable `PrinterSnapshot` values into a fixed-capacity
  queue. It never touches UI objects.
- `src/ui` renders the latest snapshot via `lv_subject`/`lv_observer` and emits
  typed `Intent` values. It never performs I/O.
- `src/core` validates intents against capabilities, operating bounds, tier
  policy, and 2 s snapshot freshness. The session performs one attempt and never
  retries an uncertain command.
- `src/hal` discovers `/dev/fb*`, `/dev/input/event*`, and
  `/sys/class/backlight/*`, converts pixels, and applies touch calibration.
- `tools/probe` is a read-only diagnostic binary for `/server/info` and object
  queries.

## Build and tiers

CMake + Ninja; production artifacts use `zig cc`, static musl, LTO, stripping,
and zero `DT_NEEDED`. `ultra-eco`/`eco` use `-Oz`; `balanced`/`pro`/`full` use
`-Os`. `eco` is the first target. Exactly one tier feature is allowed; no
printer-specific builds or `#ifdef` branches.

## Configuration

- `layout.toml`: screens/widgets, order/visibility/size, and safe `hw_guard`
  AST expressions. Invalid guards fail closed.
- `picoscreen.cfg`: compatibility/import path. Secrets never enter snapshots,
  fixtures, or logs.
- X-macro registries (`widgets.def`, `screens.def`, `settings.def`) are the
  single source of truth for list-driven UI and settings.

## Testing

- Offline fixtures and POSIX loopback servers only; no live printer in tests.
- `libs/m3e` has its own SDL2 gallery and headless RGB565 snapshot tests.
- CTest gates: unit, loopback integration, snapshot, tier/link/dependency
  inspection. Warnings are errors.

## Documentation map

- `docs/PLAN.md`: milestones and acceptance criteria.
- `docs/M3E_CATALOG.md`: m3e module and API catalog.
- `docs/WIDGET_GUIDE.md`: adding screens/widgets/settings.
- `docs/reference/html/`: visual authority only, never runtime code.
