# HCT tonal palettes

`m3_hct_palette_from_seed(seed)` extracts CAM16 hue and chroma from an LVGL
sRGB color using Material's default D65 viewing conditions.
`m3_hct_palette_tone(palette, tone)` returns an 8-bit sRGB swatch for a CIE L*
tone from 0 (black) to 100 (white). A palette stores the same requested hue and
chroma for every tone. Callers can also supply their own hue in degrees and
nonnegative CAM16 chroma.

The inverse CAM16 calculation solves for the relative luminance of the
requested tone. For a color outside sRGB, the calculation uses the gamut
boundary at that luminance and seeks the requested hue. Channel quantization
can shift the resulting hue, chroma, and tone, especially near black and white.
The existing `m3_colors()` API remains the entry point for theme roles.

Palette values are independent of DPI. Size swatches and gaps with `m3_dp()`
and apply label typography with `m3_type_apply()`.

Run `sh scripts/dynamic_color_hct.sh build/release` from the workspace root
after building. The check covers CAM16 reference values, tone accuracy, gamut
mapping, and swatch sizing for 480x320, 800x480, and 1280x720. Pass
`build/asan` to run the same check in the sanitizer build.

The viewing conditions and constant-luminance gamut mapping follow
[Material Color Utilities' HCT solver](https://github.com/material-foundation/material-color-utilities/blob/main/java/hct/HctSolver.java).
