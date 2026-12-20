#include "ui/screens/ps_spools_filter.h"

static int32_t s_selected = -1;

int32_t ps_spools_filter_selected(void) {
    return s_selected;
}

void ps_spools_filter_reset(void) {
    s_selected = -1;
}

void ps_spools_filter_select(int32_t selected) {
    s_selected = selected;
}
