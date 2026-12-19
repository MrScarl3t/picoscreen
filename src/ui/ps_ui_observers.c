#include "ui/ps_ui.h"

extern ps_ui_theme_observer s_theme_observer;
extern void *s_theme_user;
extern ps_ui_setting_observer s_setting_observer;
extern void *s_setting_user;
extern ps_ui_action_observer s_action_observer;
extern void *s_action_user;

void ps_ui_set_theme_observer(ps_ui_theme_observer observer, void *user) {
    s_theme_observer = observer;
    s_theme_user = user;
}
void ps_ui_set_setting_observer(ps_ui_setting_observer observer, void *user) {
    s_setting_observer = observer;
    s_setting_user = user;
}
void ps_ui_set_action_observer(ps_ui_action_observer observer, void *user) {
    s_action_observer = observer;
    s_action_user = user;
}
