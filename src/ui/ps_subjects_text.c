#include "ui/ps_subjects_text.h"
const char *ps_subjects_link_text(const ps_ui_model *m) {
    if (m->link_stale)
        return "Stale";
    switch (m->link_state) {
    case PS_LINK_LIVE:
        return "Live";
    case PS_LINK_CONNECTING:
        return "Connecting";
    case PS_LINK_STALE:
        return "Stale";
    default:
        return "Offline";
    }
}
const char *ps_subjects_alert_text(const ps_ui_model *m) {
    return m->alert_count > 0 && m->alerts[0][0] ? m->alerts[0] : m->snap.message;
}
