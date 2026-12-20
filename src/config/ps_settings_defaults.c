#include "config/ps_settings.h"

#include <string.h>

void ps_settings_defaults(ps_settings *settings) {
    size_t index;
    if (settings == NULL) {
        return;
    }
    memset(settings, 0, sizeof(*settings));
    for (index = 0; index < (size_t)PS_SET_COUNT; index++) {
        const ps_setting_meta *meta = ps_setting_meta_at((ps_setting_id)index);
        settings->values[index].type = meta->type;
        (void)ps_setting_parse_text(settings, meta->id, meta->default_text, NULL, 0);
    }
    for (index = 0; index < (size_t)PS_MODULE_COUNT; index++) {
        const ps_module_meta *meta = ps_module_meta_at((ps_module_id)index);
        if (meta->default_enabled) {
            settings->modules |= 1u << meta->id;
        }
    }
}
