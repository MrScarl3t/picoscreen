# PicoScreen vendored m3_factory snapshot

- Upstream: `m3_factory` (`/mnt/c/Users/Thijs/Documents/Projects/opencode/m3_factory`)
- Tag: `v1.5.0` (annotated tag object `534a29a4e57c80666d7c604fe8bdc2787675dba4`)
- Commit: `114a6d012537df930bea67f8c9d9e833a59723a9` (`v1.5.0^{}` == upstream `HEAD`)
- Imported paths: `core/`, `templates/` (only the 53 templates enabled in
  `templates/enabled.cmake` are present), `LICENSE`, `NOTICE`,
  `docs/INTEGRATION_GUIDE.md`.

## Local patches

1. `core/m3_roboto_fonts.c`: guarded the `.fallback` pointers for disabled
   Montserrat sizes (`40`, `44`, `48`) with `LV_FONT_MONTSERRAT_*`, falling
   back to `NULL`. PicoScreen's `third_party/lvgl/lv_conf.h` leaves
   `LV_FONT_MONTSERRAT_40/44/48` at `0`, so referencing the symbols directly
   fails to link. `third_party/lvgl/lv_conf.h` is unchanged.
2. `CMakeLists.txt`: minimal PicoScreen build for target `m3_factory`
   (`core/*.c` plus enabled `templates/m3_tpl_*.c`), `PUBLIC` include dirs
   `core` and `templates`, links `lvgl` and `m`. No upstream gallery, PNG
   harness, bubblewrap, or CTest.
