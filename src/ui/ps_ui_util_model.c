/* Purpose: UI capability and seed-preset helpers.
 * Ownership: Returns immutable preset storage owned by this module.
 * Threading: Read-only helpers are safe when the model is stable.
 * Lifetime: Returned preset arrays remain valid for process lifetime.
 * Related: ui/ps_ui_util.h and ui/ps_ui_types.h.
 */
#include "ui/ps_ui_util.h"

bool ps_ui_module_enabled(const ps_ui_model *model, ps_module_id id) {
    if (!model || id < 0 || id >= PS_MODULE_COUNT)
        return false;
    return model->modules == 0 || (model->modules & (1u << (uint32_t)id)) != 0;
}

bool ps_ui_queue_available(const ps_ui_model *model) {
    return model && (model->caps.flags & PS_CAP_JOB_QUEUE) != 0 &&
           ps_ui_module_enabled(model, PS_MODULE_JOB_QUEUE);
}

bool ps_ui_history_available(const ps_ui_model *model) {
    return model && (model->caps.flags & PS_CAP_HISTORY) != 0 &&
           ps_ui_module_enabled(model, PS_MODULE_HISTORY);
}

static const ps_seed_preset s_seed_presets[] = {
    {"Blue", 59, 130, 246},  {"Coral", 239, 68, 68},   {"Emerald", 16, 185, 129},
    {"Amber", 245, 158, 11}, {"Violet", 139, 92, 246}, {"Cyan", 6, 182, 212},
};

const ps_seed_preset *ps_ui_seed_presets(size_t *count) {
    if (count)
        *count = sizeof(s_seed_presets) / sizeof(s_seed_presets[0]);
    return s_seed_presets;
}
