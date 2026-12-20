#include "config/ps_policy.h"
#include "ui/ps_ui_config_internal.h"
#include "ui/screens/ps_system_network_config.h"

void ps_ui_set_cfg_preview_provider(ps_ui_cfg_preview_cb cb, void *user) {
    s_cfg_preview_cb = cb;
    s_cfg_preview_user = user;
}
size_t ps_ui_cfg_preview(char *out, size_t cap) {
    size_t len;
    if (!out || !cap || !s_cfg_preview_cb || !ps_policy_allow_config_ui())
        return 0;
    len = s_cfg_preview_cb(out, cap, s_cfg_preview_user);
    if (!len || len >= cap) {
        out[0] = '\0';
        return 0;
    }
    out[len] = '\0';
    return len;
}
void ps_ui_set_cfg_io(ps_ui_cfg_get_cb get, ps_ui_cfg_set_cb set, void *user) {
    s_cfg_get_cb = get;
    s_cfg_set_cb = set;
    s_cfg_io_user = user;
}
void ps_ui_cfg_reloaded(void) {
    ps_system_network_config_reload();
}
bool ps_ui_cfg_get(const char *key, char *out, size_t cap) {
    return key && out && cap && s_cfg_get_cb && s_cfg_get_cb(key, out, cap, s_cfg_io_user);
}
bool ps_ui_cfg_set(const char *key, const char *value) {
    return key && value && s_cfg_set_cb && ps_policy_setting_key_allowed(key) &&
           s_cfg_set_cb(key, value, s_cfg_io_user);
}
void ps_ui_set_cfg_reset_provider(ps_ui_cfg_reset_cb cb, void *user) {
    s_cfg_reset_cb = cb;
    s_cfg_reset_user = user;
}
bool ps_ui_cfg_reset(const char *key) {
    return key && s_cfg_reset_cb && ps_policy_setting_key_allowed(key) &&
           s_cfg_reset_cb(key, s_cfg_reset_user);
}
