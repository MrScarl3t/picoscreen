/* Purpose: Route virtual keyboard and IME input to an active editor.
 * Ownership: Caller owns the bridge, editor and callback contexts.
 * Threading: Call all APIs and callbacks on the LVGL display thread.
 * Lifetime: Keep the bridge at a stable address until closed or the target is deleted.
 * Related: m3_ime_bridge.c and docs/ime_bridge.md.
 */
#ifndef M3_IME_BRIDGE_H
#define M3_IME_BRIDGE_H

#include <lvgl/lvgl.h>

#include <stdbool.h>
#include <stdint.h>

typedef bool (*m3_ime_commit_cb_t)(void *user, const char *text);
typedef void (*m3_ime_session_cb_t)(void *user, uint64_t session);

typedef struct {
    /* Optional platform notification. Zero closes the keyboard. */
    m3_ime_session_cb_t session_changed;
    void *platform_user;

    /* Private state. Zero-initialize with the platform fields when creating a bridge. */
    lv_obj_t *target;
    lv_event_dsc_t *target_events;
    m3_ime_commit_cb_t commit;
    void *editor_user;
    uint64_t generation;
} m3_ime_bridge_t;

/* Open or replace the session for a live, enabled editor. Returns zero on failure.
 * The bridge closes on target defocus, disable or deletion. */
uint64_t m3_ime_bridge_open(m3_ime_bridge_t *bridge, lv_obj_t *target, m3_ime_commit_cb_t commit,
                            void *editor_user);
void m3_ime_bridge_close(m3_ime_bridge_t *bridge);

/* Pass the session that produced the input and a valid NUL-terminated UTF-8 string.
 * The editor borrows the string for the call and reports whether it applied the edit. */
bool m3_ime_bridge_commit(m3_ime_bridge_t *bridge, uint64_t session, const char *text);

/* Send an LV_KEY_* editing key. Returns whether LVGL completed dispatch. */
bool m3_ime_bridge_send_key(m3_ime_bridge_t *bridge, uint64_t session, uint32_t key);

#endif
