---
globs:
  - "**/*.slint"
  - "**/ui/**"
keywords:
  - ui
  - slint
  - layout
  - theme
  - screen
  - touch
  - navigation
---

# UI rules (Slint / touchscreen)

Status: Slint source not yet in repo. Confirm framework and version from `Cargo.toml` before following specifics.

## Structure
- Separate layout (`.slint` components: geometry, styling, bindings) from state (Rust: data models, callbacks, view models).
- Components are pure: inputs as properties, outputs as callbacks. No network or file I/O in `.slint`.
- One component per file. Reusable widgets under a shared `components/` directory.
- Theme tokens (colors, spacing, type scale) in one theme file. No hard-coded colors in screens.

## Touch and layout
- Minimum touch target: 48 px. Spacing on a 4 px grid.
- Layouts must use `HorizontalLayout`/`VerticalLayout` and proportional sizes, not absolute pixels, for responsiveness.
- Test at the target display resolution and one smaller size.

## Performance (low-resource device)
- No per-frame allocation in property bindings. Prefer `Model` updates over rebuilding lists.
- Limit animation to essential transitions.

## Fast UI check loop (WSL)
- Compile-check only: `cargo check -p <ui-crate> --message-format=short`
- Visual snapshot tests, if present: run via WSL with `--quiet`, read only failing snapshot names.
- Do not run the printer or deployment to preview UI. Use offline mock state.
