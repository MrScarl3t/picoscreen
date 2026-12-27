# Keypad and encoder focus traversal

Include `m3_focus_encoder_nav.h` on the LVGL display thread. Create an
`lv_group_t` and register controls with `lv_group_add_obj()` in traversal order.
Templates that accept a group can register their own targets. Use
`m3_focus_encoder_nav_bind()` to attach each keypad or encoder to the same group.
Pass a null group to detach a device. The caller owns the group, devices and
controls. LVGL removes deleted controls from their groups.

Have the keypad driver emit `LV_KEY_NEXT` and `LV_KEY_PREV` for traversal. Have
the encoder driver report signed `enc_diff` with its button released. Positive
detents advance and negative detents reverse in navigation mode. In edit mode
LVGL delivers rotation as keys to the focused control. For component-specific
navigation keys handled by the application, such as a vertical list's arrow
keys, call `m3_focus_encoder_nav_step()` for a single move in navigation mode.

LVGL skips disabled controls and controls hidden directly or by an ancestor.
Traversal follows group order regardless of screen layout. Set the boundary
behavior with `lv_group_set_wrap()`. The helper allocates no storage and has
no visual dimensions. Use `m3_dp()` for control geometry.

Run the headless audit against a built tree with
`sh scripts/focus_encoder_nav.sh build/release` or pass `build/asan`. It drives
both LVGL input paths at 480x320 (140 DPI), 800x480 (187 DPI) and 1280x720
(240 DPI).
