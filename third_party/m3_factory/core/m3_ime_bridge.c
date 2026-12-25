#include "m3_ime_bridge.h"

static void detach(m3_ime_bridge_t *bridge) {
    if (bridge->target)
        lv_obj_remove_event_dsc(bridge->target, bridge->target_events);
    bridge->target = NULL;
    bridge->target_events = NULL;
    bridge->commit = NULL;
    bridge->editor_user = NULL;
}

void m3_ime_bridge_close(m3_ime_bridge_t *bridge) {
    if (!bridge || !bridge->target)
        return;

    detach(bridge);
    if (bridge->session_changed)
        bridge->session_changed(bridge->platform_user, 0);
}

static void target_event(lv_event_t *event) {
    m3_ime_bridge_t *bridge = lv_event_get_user_data(event);
    if (lv_event_get_target(event) != bridge->target)
        return;

    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_DEFOCUSED || code == LV_EVENT_DELETE ||
        (code == LV_EVENT_STATE_CHANGED && lv_obj_is_disabled(bridge->target)))
        m3_ime_bridge_close(bridge);
}

uint64_t m3_ime_bridge_open(m3_ime_bridge_t *bridge, lv_obj_t *target, m3_ime_commit_cb_t commit,
                            void *editor_user) {
    if (!bridge || !target || !commit || lv_obj_is_disabled(target) ||
        bridge->generation == UINT64_MAX)
        return 0;

    lv_event_dsc_t *events =
        lv_obj_add_event_cb(target, target_event, LV_EVENT_ALL | LV_EVENT_PREPROCESS, bridge);
    if (!events)
        return 0;

    detach(bridge);
    bridge->target = target;
    bridge->target_events = events;
    bridge->commit = commit;
    bridge->editor_user = editor_user;
    const uint64_t session = ++bridge->generation;
    if (bridge->session_changed)
        bridge->session_changed(bridge->platform_user, session);
    return session;
}

static bool is_current(const m3_ime_bridge_t *bridge, uint64_t session) {
    return bridge && session && bridge->target && bridge->generation == session;
}

bool m3_ime_bridge_commit(m3_ime_bridge_t *bridge, uint64_t session, const char *text) {
    if (!text || !is_current(bridge, session))
        return false;

    return bridge->commit(bridge->editor_user, text);
}

bool m3_ime_bridge_send_key(m3_ime_bridge_t *bridge, uint64_t session, uint32_t key) {
    return is_current(bridge, session) &&
           lv_obj_send_event(bridge->target, LV_EVENT_KEY, &key) == LV_RESULT_OK;
}
