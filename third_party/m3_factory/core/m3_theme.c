#include "m3_theme.h"
#include "m3_roboto_fonts.h"

static void install_screen_font(lv_display_t *display) {
    lv_obj_t *screen = lv_display_get_screen_active(display);
    if (screen != NULL) {
        lv_obj_set_style_text_font(screen, m3_roboto_font_nearest(14, 400), 0);
    }
}

void m3_theme_install(lv_display_t *display) {
    lv_display_set_theme(display, NULL);
    install_screen_font(display);
}

void m3_theme_install_preserve(lv_display_t *display) {
    if (display == NULL) {
        return;
    }
    install_screen_font(display);
}

lv_obj_t *m3_box(lv_obj_t *parent) {
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_scrollable(obj, false);
    lv_obj_set_clickable(obj, false);
    return obj;
}
