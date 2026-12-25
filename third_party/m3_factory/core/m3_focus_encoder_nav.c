#include "m3_focus_encoder_nav.h"

bool m3_focus_encoder_nav_bind(lv_indev_t *indev, lv_group_t *group) {
    if (!indev)
        return false;

    const lv_indev_type_t type = lv_indev_get_type(indev);
    if (type != LV_INDEV_TYPE_KEYPAD && type != LV_INDEV_TYPE_ENCODER)
        return false;

    lv_indev_set_group(indev, group);
    return true;
}

void m3_focus_encoder_nav_step(lv_group_t *group, bool forward) {
    if (!group || lv_group_get_editing(group))
        return;

    if (forward)
        lv_group_focus_next(group);
    else
        lv_group_focus_prev(group);
}
