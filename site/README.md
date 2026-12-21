# GitHub Pages

`scripts/stage-release-pages.py` combines this page with the current release
channel manifests and checksum files. The highest numeric channel version
becomes the latest release shown on the site.

The optional native demo uses the same LVGL UI and deterministic mock
model as the desktop simulator. The browser build omits the native
printer runtime and uses an in-memory framebuffer and pointer bridge.
The Run 3DBenchy control feeds the sliced model's layer count into the
mock print display.

With Emscripten 4.0.23 activated, build the Pages binaries with
`emcmake cmake -S . -B /path/to/web-build -G Ninja -DPS_TIER=balanced` and
`cmake --build /path/to/web-build --target picoscreen-web`.

The browser simulator draws the actual 3DBenchy outer walls from a CuraEngine
5.0.0 slice. Each layer in `benchy.json` contains its Z height in millimetres and
the XY coordinates of continuous extrusion paths. It contains no executable
G-code. Playback is accelerated and uses a fixed duration per layer.

Creative Tools' [official STL](https://github.com/CreativeTools/3DBenchy/blob/master/Single-part/3DBenchy.stl)
is [CC0](https://www.3dbenchy.com/license/). The input STL for this slice has SHA-256
`6ab57f1c3f8e86bc3cbd302c6fa6270acf06277c6335454e922419c25d42e97e`.
The slice used the Cura 5.0.0 `creality_ender3.def.json` profile, loaded with its
parent and extruder definitions.

```sh
CuraEngine slice -m2 -j creality_ender3.def.json \
  -s layer_height=0.24 -s layer_height_0=0.24 \
  -s infill_sparse_density=10 -s infill_line_distance=4 \
  -s adhesion_type=none -s support_enable=false \
  -s machine_center_is_zero=true -s center_object=true \
  -o benchy.gcode -l 3DBenchy.stl
python3 site/benchy-paths.py benchy.gcode site/benchy.json
```
