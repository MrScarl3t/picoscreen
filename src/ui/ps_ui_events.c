/*
 * Purpose: Implements the bounded UI event ring and model transition observer.
 * Ownership: Module owns one static ring of PS_UI_EVENTS_MAX events.
 * Threading: Single UI thread only; no locks.
 * Lifetime: No heap; snapshots are copied into the caller's buffer.
 * Related: ui/ps_ui_events.h, core/ps_time.h, core/ps_types.h
 */
#include "ui/ps_ui_events.h"

#include <stdio.h>
#include <string.h>

#include "core/ps_time.h"

static ps_ui_event s_events[PS_UI_EVENTS_MAX];
static size_t s_head;
static size_t s_count;

static bool s_seeded;
static ps_print_state s_last_state;
static uint8_t s_last_alert_count;
static char s_last_alert[PS_MESSAGE_MAX];
static int32_t s_last_link;
static bool s_last_stale;

static void copy_text(char *dst, size_t cap, const char *src) {
    if (cap == 0)
        return;
    if (!src)
        src = "";
    snprintf(dst, cap, "%s", src);
}

void ps_ui_events_record(const char *title, const char *detail) {
    ps_ui_event *slot = &s_events[s_head];
    memset(slot, 0, sizeof(*slot));
    slot->at_ms = ps_now_ms();
    copy_text(slot->title, sizeof(slot->title), title);
    copy_text(slot->detail, sizeof(slot->detail), detail);
    slot->acknowledged = false;
    s_head = (s_head + 1u) % PS_UI_EVENTS_MAX;
    if (s_count < PS_UI_EVENTS_MAX)
        s_count++;
}

size_t ps_ui_events_snapshot(ps_ui_event *out, size_t max) {
    size_t written;
    if (!out || max == 0 || s_count == 0)
        return 0;
    written = s_count < max ? s_count : max;
    for (size_t i = 0; i < written; i++) {
        size_t offset = (s_head + PS_UI_EVENTS_MAX - 1u - i) % PS_UI_EVENTS_MAX;
        out[i] = s_events[offset];
    }
    return written;
}

const ps_ui_event *ps_ui_events_at(size_t index) {
    if (index >= s_count)
        return NULL;
    size_t offset = (s_head + PS_UI_EVENTS_MAX - 1u - index) % PS_UI_EVENTS_MAX;
    return &s_events[offset];
}

void ps_ui_events_acknowledge_all(void) {
    for (size_t i = 0; i < s_count; i++) {
        size_t offset = (s_head + PS_UI_EVENTS_MAX - 1u - i) % PS_UI_EVENTS_MAX;
        s_events[offset].acknowledged = true;
    }
}

bool ps_ui_events_has_unread(void) {
    for (size_t i = 0; i < s_count; i++) {
        size_t offset = (s_head + PS_UI_EVENTS_MAX - 1u - i) % PS_UI_EVENTS_MAX;
        if (!s_events[offset].acknowledged)
            return true;
    }
    return false;
}

size_t ps_ui_events_count(void) {
    return s_count;
}

static void observe_alerts(const ps_ui_model *model) {
    uint8_t count = model->alert_count;
    if (count > PS_UI_ALERTS_MAX)
        count = PS_UI_ALERTS_MAX;
    const char *first = count > 0 ? model->alerts[0] : "";
    if (count == s_last_alert_count && strcmp(first, s_last_alert) == 0)
        return;
    if (count == 0) {
        ps_ui_events_record("Alert cleared", "All alerts cleared");
    } else if (count != s_last_alert_count && strcmp(first, s_last_alert) == 0) {
        char detail[64];
        snprintf(detail, sizeof(detail), "%u active alerts", (unsigned)count);
        ps_ui_events_record("Alerts updated", detail);
    } else {
        ps_ui_events_record("Alert", first);
    }
}

static void observe_link(int32_t state, bool stale) {
    if (state == s_last_link && stale == s_last_stale)
        return;
    bool was_online = s_last_link == PS_LINK_LIVE || s_last_link == PS_LINK_STALE;
    if (state == PS_LINK_LIVE && !stale) {
        if (was_online)
            ps_ui_events_record("Link state", "Connection live and fresh");
        else
            ps_ui_events_record("Connection restored", "Moonraker link live");
    } else if (state == PS_LINK_STALE || (state == PS_LINK_LIVE && stale)) {
        if (s_last_link == PS_LINK_LIVE && !s_last_stale)
            ps_ui_events_record("Link stale", "Readings are stale");
        else if (!was_online)
            ps_ui_events_record("Connection restored", "Link live but stale");
        else
            ps_ui_events_record("Link state", "Link stale");
    } else if (state == PS_LINK_CONNECTING) {
        if (!was_online)
            ps_ui_events_record("Connecting", "Retrying Moonraker link");
        else
            ps_ui_events_record("Link state", "Connecting");
    } else {
        if (was_online)
            ps_ui_events_record("Connection lost", "Moonraker link offline");
        else if (s_last_link == PS_LINK_CONNECTING)
            ps_ui_events_record("Connection failed", "Moonraker link offline");
        else
            ps_ui_events_record("Link state", "Offline - disconnected");
    }
}

void ps_ui_events_observe(const ps_ui_model *model) {
    if (!model)
        return;
    ps_print_state state = model->snap.state;
    uint8_t alert_count = model->alert_count;
    if (alert_count > PS_UI_ALERTS_MAX)
        alert_count = PS_UI_ALERTS_MAX;
    const char *first_alert = alert_count > 0 ? model->alerts[0] : "";
    int32_t link = model->link_state;
    bool stale = model->link_stale;

    if (!s_seeded) {
        s_seeded = true;
        s_last_state = state;
        s_last_alert_count = alert_count;
        copy_text(s_last_alert, sizeof(s_last_alert), first_alert);
        s_last_link = link;
        s_last_stale = stale;
        return;
    }

    if (state != s_last_state) {
        ps_ui_events_record("Print state", ps_print_state_name(state));
        s_last_state = state;
    }
    observe_alerts(model);
    s_last_alert_count = alert_count;
    copy_text(s_last_alert, sizeof(s_last_alert), first_alert);

    observe_link(link, stale);
    s_last_link = link;
    s_last_stale = stale;
}
