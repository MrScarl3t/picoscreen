#include "ui/ps_ui_history.h"

static ps_temp_sample_t s_history[PS_UI_TEMP_HISTORY_MAX];
static size_t s_history_head;
static size_t s_history_count;
static bool s_history_reset_pending;

void ps_ui_history_push(const ps_ui_model *model) {
    ps_temp_sample_t sample;
    size_t last;
    if (!model)
        return;
    sample.at_ms = model->snap.updated_monotonic_ms;
    sample.hotend_c = model->snap.hotend.current_c;
    sample.bed_c = model->snap.bed.current_c;
    sample.chamber_c = model->snap.chamber.current_c;
    sample.mcu_c = model->mcu_temp_valid ? model->mcu_temp_c : -1.0f;
    sample.host_c = model->host_temp_valid ? model->host_temp_c : -1.0f;
    if (s_history_count) {
        last = (s_history_head + PS_UI_TEMP_HISTORY_MAX - 1) % PS_UI_TEMP_HISTORY_MAX;
        if (s_history[last].at_ms == sample.at_ms && s_history[last].hotend_c == sample.hotend_c &&
            s_history[last].bed_c == sample.bed_c &&
            s_history[last].chamber_c == sample.chamber_c &&
            s_history[last].mcu_c == sample.mcu_c && s_history[last].host_c == sample.host_c)
            return;
    }
    s_history[s_history_head] = sample;
    s_history_head = (s_history_head + 1) % PS_UI_TEMP_HISTORY_MAX;
    if (s_history_count < PS_UI_TEMP_HISTORY_MAX)
        s_history_count++;
}

void ps_ui_temp_history_reset(void) {
    s_history_head = 0;
    s_history_count = 0;
    s_history_reset_pending = true;
}

bool ps_ui_history_take_reset_pending(void) {
    bool pending = s_history_reset_pending;
    s_history_reset_pending = false;
    return pending;
}

const ps_temp_sample_t *ps_ui_history_at(size_t index) {
    if (index >= s_history_count)
        return NULL;
    size_t oldest =
        (s_history_head + PS_UI_TEMP_HISTORY_MAX - s_history_count) % PS_UI_TEMP_HISTORY_MAX;
    return &s_history[(oldest + index) % PS_UI_TEMP_HISTORY_MAX];
}

size_t ps_ui_history_count(void) {
    return s_history_count;
}

size_t ps_ui_temp_history(ps_temp_sample_t *out, size_t max) {
    size_t count = (s_history_count < max) ? s_history_count : max;
    if (!out || !max)
        return 0;
    for (size_t i = 0; i < count; i++)
        out[i] = *ps_ui_history_at(i);
    return count;
}
