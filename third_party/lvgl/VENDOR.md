# Vendored LVGL

- Version: **v9.6.0**
- Source mirror: `https://gitee.com/mirrors/lvgl.git` (tag `v9.6.0`; GitHub was
  unreachable from the build environment)
- Vendored directories/files: `src/`, `include/`, `env_support/cmake/`,
  `CMakeLists.txt`, `lvgl.h`, `lvgl_private.h`, `lv_version.h`,
  `lv_conf_template.h`, `LICENCE.txt`
- Removed upstream directories: `.git/`, `demos/`, `examples/`, `docs/`,
  `tests/`, `scripts/`, `configs/`, `libs/`, and non-CMake `env_support` trees.
  None of them are required while `LV_BUILD_TESTS=OFF`,
  `LV_BUILD_USE_KCONFIG=OFF`, `LV_BUILD_SET_CONFIG_OPTS=OFF`, and
  `CONFIG_LV_BUILD_DEMOS=OFF` / `CONFIG_LV_BUILD_EXAMPLES=OFF`.
- Configuration: `lv_conf.h` in this directory (RGB565, 128 KiB builtin
  allocator, observer/flex/grid, fbdev+evdev, no SDL/FreeType/SVG/ThorVG).
- Do not edit `src/` or `include/`; patch `lv_conf.h` instead.

## Standalone configure

```sh
cmake -S third_party/lvgl -B "$HOME/.cache/picoscreen-lvgl-build" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DLV_BUILD_CONF_PATH="$PWD/third_party/lvgl/lv_conf.h" \
  -DCONFIG_LV_BUILD_DEMOS=OFF \
  -DCONFIG_LV_BUILD_EXAMPLES=OFF \
  -DCONFIG_LV_USE_THORVG=OFF \
  -DLV_FETCH_DEPENDENCIES=OFF \
  -DLV_USE_FIND_PACKAGE=OFF \
  -DLV_USE_PKG_CONFIG=OFF \
  -DLV_BUILD_TESTS=OFF
cmake --build "$HOME/.cache/picoscreen-lvgl-build" --parallel
```
