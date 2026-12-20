#include "ui/ps_ui.h"
#include "ui/screens/ps_system_pages.h"

ps_system_section ps_system_section_current(void) {
    return (ps_system_section)ps_ui_screen_subtab(PS_SCREEN_ID_system);
}

void ps_system_section_set(ps_system_section section) {
    int32_t value = (int32_t)section;
    if (value < 0 || value > (int32_t)PS_SYS_COUNT)
        value = (int32_t)PS_SYS_COUNT;
    ps_ui_set_screen_subtab(PS_SCREEN_ID_system, value);
}

/* Cross-screen entry used by Spools and nested links; section state updates
 * immediately while the screen rebuild is deferred to the next LVGL tick. */
static void show_system_async(void *unused) {
    (void)unused;
    ps_ui_show_screen(PS_SCREEN_ID_system);
}

void ps_system_open_section(lv_obj_t *parent, const ps_ui_ctx *ctx, ps_system_section section) {
    (void)parent;
    (void)ctx;
    int32_t from = ps_ui_model_get()->active_screen;
    if (from >= 0 && from != PS_SCREEN_ID_system)
        ps_ui_nav_push(from, ps_ui_screen_subtab(from));
    ps_system_section_set(section);
    lv_async_call(show_system_async, NULL);
}
