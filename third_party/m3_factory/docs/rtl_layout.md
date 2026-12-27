# RTL layout and bidirectional text

Set `LV_BASE_DIR_LTR` or `LV_BASE_DIR_RTL` on the LVGL layout container. Child
styles inherit that direction unless overridden. For a template with an explicit
`rtl` config flag, read the surrounding scope with `m3_rtl_layout_is_rtl()` and
pass the flag through the template's create or sync call. `LV_BASE_DIR_AUTO` is
for text direction detection. Set geometry direction explicitly.

Keep labels in logical UTF-8 order and let LVGL handle visual reordering. On a
physical-coordinate surface, give translatable labels a paragraph direction
independent of the surface's geometry. For fixed numeric badge strings such as
`99+`, keep the label LTR in both layouts. Enable `LV_USE_BIDI=1` in the host
LVGL build for mixed-script ordering. The host also needs a font with the target
glyphs and, for contextual Arabic or Persian letter forms, the corresponding
LVGL shaping support.

## Template audit

| Templates | Direction handling and audit findings |
| --- | --- |
| Divider | Sync reads inherited direction and moves the horizontal inset to logical start. A vertical inset stays at the top. |
| Button, checkbox, card header, list item | Rows use LVGL flex and inherit direction. The headless check covers button slot order and label direction. Review explicit alignment and directional glyphs separately from row order. |
| Badge, badged box | `cfg.rtl` selects an explicit anchor and the count label is LTR. LVGL also mirrors alignment on an RTL placement parent, so passing `rtl = true` on an RTL parent can mirror the anchor twice. Use an LTR badge placement parent with the explicit flag. Badged box positions its badge inside its root, so isolate the wrapper if using its flag under an RTL scope. |
| Side sheet, navigation drawer, carousel | These templates use a physical LTR surface and apply the config flag to placement. The side sheet also sets paragraph direction on its panel. Drawer row labels inherit the LTR surface even when the drawer moves right. The carousel reverses horizontal drag and arrow-key mapping with its flag. |
| Range slider, date picker | Their flags explicitly change visual ordering and horizontal input. The range slider maps both pointer values and arrows. The date picker maps columns, navigation arrows, and horizontal focus movement. Recheck manual offsets and alignment under inherited RTL before combining the flag with an RTL parent. |
| Top app bar, tabs, navigation bar, navigation suite scaffold, slider | These paths contain explicit positions, alignments, or horizontal key handling. They need a joint review of child bounds, indicators, glyphs, and input mapping before assuming locale parity. |
| Menu, exposed dropdown menu | Top-layer overlays pin their direction to LTR for physical placement. Their row labels currently inherit that direction, so a change to the caller's scope alone leaves the popup paragraphs LTR. |
| Text field, multiline text field, secure text field, search bar | Caret movement, selection across runs, and hit testing need their own mixed-text input checks. |

Use `m3_dp()` for offsets, padding, and hit areas, and `m3_type_apply()` or
`m3_sp()` for text tokens. Mirror horizontal placement and directional glyphs
where they represent logical start and end. Keep data, text, and focus order
logical, then verify coordinate-to-value and arrow-key mapping separately.

## Headless checks

`test_rtl_layout` runs both directions at 480x320 (140 DPI), 800x480 (187 DPI),
and 1280x720 (240 DPI). It checks divider insets and thickness, button icon and
label order, badge anchoring and count direction, and side-sheet start/end
placement. In both build configurations it checks logical UTF-8 and inherited
paragraph direction on the button and sheet title. With `LV_USE_BIDI=1` it also
checks visual positions for mixed Hebrew, Latin, and digit runs using font
metrics in a headless LVGL display.

Run the check against a built tree with `sh scripts/rtl_layout.sh build/release`
or `sh scripts/rtl_layout.sh build/asan`. To exercise visual reordering with the
factory's config, build a second tree with the compile definition applied to
LVGL and its callers. Pass `-DM3_LVGL_DIR=/path/to/lvgl` when the checkout is
outside the default location.

```sh
cmake -S . -B build/bidi -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS=-DLV_USE_BIDI=1
cmake --build build/bidi --target test_rtl_layout
sh scripts/rtl_layout.sh build/bidi
```
