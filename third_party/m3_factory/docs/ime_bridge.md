# Virtual keyboard and IME bridge

Include `m3_ime_bridge.h` and keep one zero-initialized bridge per independent
keyboard or IME. Set `session_changed` and `platform_user` to connect a backend.
The callback receives a new nonzero session ID when the keyboard should open
or retarget, and zero when it should close. Keep keyboard controls out of the
editor's focus group so tapping a key preserves editor focus. The callback runs
synchronously and may update the backend. Defer any focus or bridge changes it
needs to make until the callback returns.

On an editable field's `LV_EVENT_FOCUSED`, call `m3_ime_bridge_open()` with the
editor object and a commit adapter. For a single-line text field the adapter
can be as small as this.

```c
static bool replace_selection(void *user, const char *text) {
    return m3_tpl_text_field_replace_selection(user, text);
}
```

Use the corresponding replacement function for multiline input. The adapter
owns edit policy, including read-only state and whether it accepts newlines.
Avoid opening a session for read-only fields and call `m3_ime_bridge_close()`
when an active field becomes read-only, is hidden, or is dismissed by the app.
Defocus, LVGL disable, and deletion of the editor or its parent close the active
session automatically. Keep callback data alive through closure and retain the
same bridge object for the lifetime of the backend's queued input.

The backend owns IME composition, candidate display, and cancellation. Pass
only committed, valid, NUL-terminated UTF-8 to `m3_ime_bridge_commit()`. The
editor receives the whole string in one call, which lets it replace the current
selection as a single edit. Route editing keys such as `LV_KEY_BACKSPACE`
through `m3_ime_bridge_send_key()`. Each queued input carries the session ID it
was generated for. Deliver it on the LVGL thread so an old commit or key cannot
reach a newly focused editor. For secure inputs, the application decides whether
to enable platform input and configures the backend's privacy mode before opening.

The bridge owns no visual dimensions. Use `m3_dp()` for the keyboard's height,
insets, spacing, and hit targets, and `m3_type_apply()` or `m3_sp()` for text
tokens. Scale keyboard and editor geometry with the same display density.

Run `sh scripts/ime_bridge.sh build/release` or pass `build/asan` to run the
registered headless CTest check. It uses actual text fields with a mock keyboard
at 480x320 (140 DPI), 800x480 (187 DPI), and 1280x720 (240 DPI).
