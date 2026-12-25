# Integration guide

Use the factory as an isolated CMake project. The default LVGL source is
../third_party/lvgl, read-only. Override M3_LVGL_DIR when relocating the factory.
Dependencies are LVGL 9.6, CMake, Ninja, a C11 compiler, libpng, Python 3 and
bubblewrap. The memory framebuffer path needs no display server or SDL.

- Scripts: scripts/run_loop.sh --dry-run, scripts/run_loop.sh --only divider,
  scripts/run_loop.sh --limit 3, scripts/verify_component.sh --all.
- STOP is checked before each component. Remove it to resume. DONE items are
  skipped. Retry a quarantined item explicitly with --only NAME.
- Put an authenticated Codex CLI on PATH. The runner starts a fresh
  `codex exec` session for each attempt, using `gpt-6.2-sol` with `high` effort
  by default. Override those with `--model ID` and `--effort LEVEL`. Set
  `M3_SESSION_TIMEOUT` to override the 1200-second session timeout.
- The loop stages the spec, reference and owned files in an isolated workspace.
  It copies back only the component's template header, source and test. The external
  gate handles registration and builds. Attempt logs are saved as `codex.log`
  under `.runtime/attempts.*`, or under `quarantine/NAME/` after three failed gates.
- A Codex authentication or account-limit error stops the loop and leaves the
  component PENDING. Resolve the error and use the printed resume command.
- The scale and cards use the AndroidX Material 3 1.5.0 source archive
  (https://dl.google.com/dl/android/maven2/androidx/compose/material3/material3-android/1.5.0/material3-android-1.5.0-sources.jar).
  PicoScreen-specific behavior comes from the approved local golden sample.
  Scroll field and side sheet are project adaptations.
- The native seed palette uses gamut-limited CIELAB tones. The seven polygon
  profiles are native approximations. The gallery uses LVGL Montserrat bitmaps,
  approximating sp with the nearest baked size, and keeps weight in the tokens.
- PNG checks decode the exact six presets, inspect the stage independently of the
  toolbar and check exact decoded duplicate stages. The Sol pass assesses visual fidelity.

For drop-in use, copy core and only enabled templates into the chosen module,
use the existing application's LVGL instance and enable the required draw/font
features. Install the theme before creating its display objects. Pass the
application's DPI, accessible font scale and motion setting in a long-lived
m3_context_t. Keep each component's state alive until its root is deleted and
call sync after application state changes. Bring across the relevant tests
and adapt the PNG runner only if the host harness uses a different framebuffer.
