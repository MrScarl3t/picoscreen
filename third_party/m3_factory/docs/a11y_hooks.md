# Accessibility hooks

Include `m3_a11y_hooks.h` to publish a control's accessible name, role and state
to an application-provided callback. Pass a pointer to a caller-owned
`m3_a11y_hooks_t` containing the callback and its context. A null hook or a
zero-initialized hook disables delivery.

Call `m3_a11y_publish()` on the LVGL display thread after creating the control
and after applying semantic changes. Each call delivers the complete snapshot
synchronously. Supply the live LVGL object, a localized UTF-8 label (or null
when absent), one role and a bitwise OR of applicable state flags.

```c
m3_a11y_publish(hooks, object, "Wi-Fi", M3_A11Y_ROLE_SWITCH,
                M3_A11Y_STATE_CHECKED | M3_A11Y_STATE_FOCUSED);
```

The object and label are borrowed for the callback. Copy the label if it needs
to outlive the call. The application owns the hook and is responsible for
connecting the callback to its accessibility backend and managing any retained
object identities through LVGL deletion. Publication registers no LVGL events
and allocates no storage. The payload carries semantic data only and has no
density or typography inputs.

Run the CTest check for the 480×320, 800×480 and 1280×720 presets with
`bash scripts/a11y_hooks.sh build/release` or pass `build/asan` for the
sanitizer build.
