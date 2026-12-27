# Material Symbols subset

The core atlas supplies Outlined `search`, `more_vert`, and `filter_list` glyphs
for image slots in search fields, toolbars, and filter controls. Each glyph uses
a 24 dp square via `m3_dp()`. Display density sets the size. Font scaling applies
to the surrounding text through the usual type tokens.

Create an `lv_image` inside the control and apply a glyph with the control's
foreground color role. The image is decorative and follows its parent. Give
the parent control its hit target and accessible name. Call the same function
when the glyph, density, or color role changes.

```c
#include "m3_material_symbols_subset.h"

lv_obj_t *icon = lv_image_create(control);
if (m3_material_symbol_apply(icon, M3_MATERIAL_SYMBOL_SEARCH, ctx->density,
                             ctx->colors.on_surface_variant)) {
    lv_obj_center(icon);
}
```

The atlas stores one 24 × 24 A8 mask per glyph, totaling 1,728 bytes of alpha
data. LVGL scales and tints each mask at draw time. The alpha masks come from
Google's Material Symbols Outlined paths at 24 dp, weight 400, fill 0, and
grade 0. The paths are copyright Google LLC and licensed under Apache 2.0.
[Material Symbols source](https://github.com/google/material-design-icons/tree/master/symbols/web)

The generator uses only the Python standard library and the checked-in
outlines. Run it from the factory root to regenerate or verify the atlas.

```sh
python3 scripts/material_symbols_subset.py
python3 scripts/material_symbols_subset.py --check
```

The headless check renders each glyph in both themes and verifies the tint,
transparency, and slot size at 480×320 (140 DPI), 800×480 (187 DPI), and
1280×720 (240 DPI). Run it from a built Release or ASan tree.

```sh
ctest --test-dir build/release --output-on-failure --no-tests=error -R '^test_material_symbols_subset$'
```
