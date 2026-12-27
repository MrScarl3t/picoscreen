# Adaptive window class

Include `m3_adaptive_window_class.h` and pass the viewport width in pixels and
its density to `m3_window_class()`. The classifier converts the 600 dp and
840 dp breakpoints to pixels with `m3_dp()`, which rounds to the nearest
pixel. Height and font scale do not affect the result.

| Class | Viewport width in pixels |
| --- | --- |
| Compact | Below `m3_dp(density, 600)` |
| Medium | From `m3_dp(density, 600)` up to but excluding `m3_dp(density, 840)` |
| Expanded | At or above `m3_dp(density, 840)` |

| Gallery preset | DPI | Medium starts at | Expanded starts at | Class |
| --- | ---: | ---: | ---: | --- |
| 480×320 | 140 | 525 px | 735 px | Compact |
| 800×480 | 187 | 701 px | 982 px | Medium |
| 1280×720 | 240 | 900 px | 1260 px | Expanded |

Run the check against a configured build with `bash scripts/adaptive_window_class.sh build/release`.
