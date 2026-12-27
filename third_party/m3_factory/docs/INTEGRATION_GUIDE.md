# Integration guide

Use the factory as an isolated CMake project. The default LVGL source is
../third_party/lvgl, read-only. Override M3_LVGL_DIR when relocating the factory.
Dependencies are LVGL 9.6, CMake, Ninja, a C11 compiler, libpng, Python 3 and
bubblewrap. The memory framebuffer path needs no display server or SDL.

- Verification gate: `scripts/verify_component.sh --all` (or pass a single
  enabled component name). It checks formatting and policy, builds/tests Release
  and ASan/UBSan, and updates `screenshots/`.
- The scale and cards use the AndroidX Material 3 1.5.0 source archive
  (https://dl.google.com/dl/android/maven2/androidx/compose/material3/material3-android/1.5.0/material3-android-1.5.0-sources.jar).
  PicoScreen-specific behavior comes from the approved local golden sample.
  Scroll field and side sheet are project adaptations.
- The native seed palette uses CAM16 + CIE L* HCT tonal palettes
  (`core/m3_dynamic_color_hct.c`). The seven polygon profiles are native
  approximations. Typography uses baked Roboto bitmap fonts
  (`core/m3_roboto_fonts.c`), with LVGL Montserrat enabled only as a `#if`
  fallback, keeping weight in the tokens.
- PNG checks decode the exact six presets, inspect the stage independently of the
  toolbar and check exact decoded duplicate stages. The Sol pass assesses visual fidelity.

For drop-in use, copy core and only enabled templates into the chosen module,
use the existing application's LVGL instance and enable the required draw/font
features. Install the theme before creating its display objects. Pass the
application's DPI, accessible font scale and motion setting in a long-lived
m3_context_t. Keep each component's state alive until its root is deleted and
call sync after application state changes. Bring across the relevant tests
and adapt the PNG runner only if the host harness uses a different framebuffer.
