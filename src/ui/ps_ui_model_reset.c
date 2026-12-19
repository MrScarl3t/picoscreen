/* See ps_ui_model_reset.h. */
#include "ui/ps_ui_model_reset.h"

void ps_ui_reset_diag(ps_diag *d) {
    if (!d)
        return;
    d->rss_kib = 0;
    d->hwm_kib = 0;
    d->pss_kib = 0;
    d->anon_kib = 0;
    d->private_dirty_kib = 0;
    d->flush_count = 0;
    d->elapsed_ms = 0;
    d->ws_reconnects = 0;
    d->ws_rtt_ms = 0;
    d->ws_messages = 0;
    d->fps_x10 = 0;
    d->cpu_pct_x10 = 0;
    d->uptime_s = 0;
    d->proc_ok = false;
}
