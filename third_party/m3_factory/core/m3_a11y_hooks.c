#include "m3_a11y_hooks.h"
#include <stddef.h>

void m3_a11y_publish(const m3_a11y_hooks_t *hooks, const lv_obj_t *object, const char *label,
                     m3_a11y_role_t role, uint32_t state) {
    if (hooks != NULL && hooks->callback != NULL) {
        hooks->callback(hooks->user, object, label, role, state);
    }
}
