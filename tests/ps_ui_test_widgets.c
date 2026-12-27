#include "ps_ui_test_harness.h"

lv_obj_t *find_vertical_scrollable(lv_obj_t *obj) {
    if (!obj)
        return NULL;
    if (lv_obj_is_scrollable(obj) && lv_obj_get_child_count(obj) > 0 &&
        (lv_obj_get_scroll_dir(obj) & LV_DIR_VER) != 0)
        return obj;
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++) {
        lv_obj_t *found = find_vertical_scrollable(lv_obj_get_child(obj, (int32_t)i));
        if (found)
            return found;
    }
    return NULL;
}
static bool is_rainbow_pill_obj(lv_obj_t *pill) {
    if (!pill || lv_obj_get_child_count(pill) != 7)
        return false;
    lv_obj_t *band = lv_obj_get_child(pill, 0);
    return band && lv_obj_get_child_count(band) == 0 && !lv_obj_is_clickable(pill);
}

lv_obj_t *find_rainbow_button(lv_obj_t *obj) {
    if (!obj)
        return NULL;
    if (lv_obj_is_clickable(obj) || lv_obj_has_state(obj, LV_STATE_DISABLED)) {
        lv_obj_t *pill = lv_obj_get_child(obj, -1);
        if (is_rainbow_pill_obj(pill))
            return obj;
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++) {
        lv_obj_t *found = find_rainbow_button(lv_obj_get_child(obj, (int32_t)i));
        if (found)
            return found;
    }
    return NULL;
}

lv_obj_t *rainbow_pill(lv_obj_t *content) {
    lv_obj_t *button = find_rainbow_button(content);
    if (!button)
        return NULL;
    lv_obj_t *pill = lv_obj_get_child(button, -1);
    return is_rainbow_pill_obj(pill) ? pill : NULL;
}

void collect_sliders(lv_obj_t *obj, lv_obj_t **out, int *count, int max) {
    if (!obj || *count >= max)
        return;
    if (ps_ui_m3_is_slider(obj)) {
        out[(*count)++] = obj;
        return;
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++)
        collect_sliders(lv_obj_get_child(obj, (int32_t)i), out, count, max);
}

lv_obj_t *test_ui_find_label_text(lv_obj_t *obj, const char *text, bool prefix) {
    if (!obj)
        return NULL;
    if (lv_obj_check_type(obj, &lv_label_class)) {
        const char *label = lv_label_get_text(obj);
        if (label) {
            bool match =
                prefix ? strncmp(label, text, strlen(text)) == 0 : strcmp(label, text) == 0;
            if (match)
                return obj;
        }
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++) {
        lv_obj_t *found = test_ui_find_label_text(lv_obj_get_child(obj, (int32_t)i), text, prefix);
        if (found)
            return found;
    }
    return NULL;
}

int test_ui_count_label_text(lv_obj_t *obj, const char *text, bool prefix) {
    int count = 0;
    if (!obj)
        return 0;
    if (lv_obj_check_type(obj, &lv_label_class)) {
        const char *label = lv_label_get_text(obj);
        if (label) {
            bool match =
                prefix ? strncmp(label, text, strlen(text)) == 0 : strcmp(label, text) == 0;
            if (match)
                count++;
        }
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++)
        count += test_ui_count_label_text(lv_obj_get_child(obj, (int32_t)i), text, prefix);
    return count;
}

#if PS_TIER_ID >= 3
bool float_near(float actual, float expected, float tolerance) {
    float diff = actual - expected;
    if (diff < 0.0f)
        diff = -diff;
    return diff <= tolerance;
}
#endif

lv_obj_t *test_ui_find_textarea(lv_obj_t *obj) {
    if (!obj)
        return NULL;
    if (lv_obj_check_type(obj, &lv_textarea_class))
        return obj;
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++) {
        lv_obj_t *found = test_ui_find_textarea(lv_obj_get_child(obj, (int32_t)i));
        if (found)
            return found;
    }
    return NULL;
}

lv_obj_t *find_card_by_title(lv_obj_t *root, const char *title) {
    lv_obj_t *label = test_ui_find_label_text(root, title, false);
    return label ? lv_obj_get_parent(label) : NULL;
}

bool effectively_visible(lv_obj_t *obj) {
    while (obj) {
        if (lv_obj_is_hidden(obj))
            return false;
        obj = lv_obj_get_parent(obj);
    }
    return true;
}

lv_obj_t *test_ui_label_button(lv_obj_t *root, const char *label_text) {
    lv_obj_t *label = test_ui_find_label_text(root, label_text, false);
    lv_obj_t *parent = label ? lv_obj_get_parent(label) : NULL;
    for (lv_obj_t *obj = parent; obj && obj != root; obj = lv_obj_get_parent(obj)) {
        if (lv_obj_is_clickable(obj) || lv_obj_has_state(obj, LV_STATE_DISABLED))
            return obj;
    }
    return parent;
}

void test_ui_click_label_button(lv_obj_t *root, const char *label_text) {
    lv_obj_t *button = test_ui_label_button(root, label_text);
    PS_CHECK(button != NULL);
    if (button)
        lv_obj_send_event(button, LV_EVENT_CLICKED, NULL);
}

int count_buttons(lv_obj_t *obj) {
    int count = 0;
    if (!obj)
        return 0;
    if (lv_obj_check_type(obj, &lv_button_class))
        count++;
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++)
        count += count_buttons(lv_obj_get_child(obj, (int32_t)i));
    return count;
}

lv_obj_t *find_square_obj(lv_obj_t *obj, int32_t min_size) {
    int32_t w;
    int32_t h;
    if (!obj)
        return NULL;
    w = lv_obj_get_width(obj);
    h = lv_obj_get_height(obj);
    if (w >= min_size && h >= min_size && w - h <= 2 && h - w <= 2)
        return obj;
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++) {
        lv_obj_t *found = find_square_obj(lv_obj_get_child(obj, (int32_t)i), min_size);
        if (found)
            return found;
    }
    return NULL;
}

/* Media cards always own exactly three shared card slots (header/body/footer). */
lv_obj_t *tile_card_for_label(lv_obj_t *root, const char *name) {
    lv_obj_t *obj = test_ui_find_label_text(root, name, false);
    while (obj) {
        lv_obj_t *parent = lv_obj_get_parent(obj);
        if (!parent)
            return NULL;
        if (lv_obj_get_child_count(parent) == 3)
            return parent;
        obj = parent;
    }
    return NULL;
}
int segment_disabled_state(lv_obj_t *root, const char *text) {
    lv_obj_t *label = test_ui_find_label_text(root, text, false);
    lv_obj_t *chip = label ? lv_obj_get_parent(label) : NULL;
    lv_obj_t *bar = chip ? lv_obj_get_parent(chip) : NULL;
    if (!chip || !bar)
        return -1;
    return lv_obj_has_state(chip, LV_STATE_DISABLED) && lv_obj_has_state(bar, LV_STATE_DISABLED);
}
