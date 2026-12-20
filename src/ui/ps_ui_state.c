#include "config/ps_policy.h"
#include "ui/ps_ui_internal.h"

ps_ui_model s_model;
ps_ui_ctx ps_ui_context;
lv_obj_t *ps_ui_parent;
lv_obj_t *ps_ui_top_layer;

bool ps_ui_effective_dev_mode(bool requested) {
#if PS_OEM_LOCK_DEV
    (void)requested;
    return false;
#else
    return requested && ps_policy_allow_dev_mode();
#endif
}

bool ps_ui_screen_eligible(int32_t index) {
#define PS_SCREEN_GUARD_always true
#define PS_SCREEN_GUARD_terminal ps_policy_allow_terminal()
#define PS_SCREEN_GUARD_dev_mode ps_ui_effective_dev_mode(s_model.dev_mode)
#define PS_SCREEN_TIER_eco 1
#define PS_SCREEN_TIER_balanced 3
    switch (index) {
#define X(id, icon, title, symbol, guard, tier) \
    case PS_SCREEN_ID_##id:                     \
        return PS_TIER_ID >= PS_SCREEN_TIER_##tier && PS_SCREEN_GUARD_##guard;
#include "ui/screens.def"
#undef X
    default:
        return false;
    }
#undef PS_SCREEN_GUARD_always
#undef PS_SCREEN_GUARD_terminal
#undef PS_SCREEN_GUARD_dev_mode
#undef PS_SCREEN_TIER_eco
#undef PS_SCREEN_TIER_balanced
}

int32_t ps_ui_allowed_screen(int32_t index) {
    if (ps_ui_screen_eligible(index))
        return index;
#if !PS_OEM_LOCK_DEV
    if (index == PS_SCREEN_ID_dev)
        return PS_SCREEN_ID_system;
#endif
    return PS_SCREEN_ID_home;
}

int32_t ps_ui_screen_count(void) {
    return PS_SCREEN_ID_COUNT;
}

const ps_ui_model *ps_ui_model_get(void) {
    return &s_model;
}

lv_obj_t *ps_ui_layer(void) {
    return ps_ui_top_layer ? ps_ui_top_layer : lv_layer_top();
}

const ps_ui_ctx *ps_ui_ctx_get(void) {
    return &ps_ui_context;
}
