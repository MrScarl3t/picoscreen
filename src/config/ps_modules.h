/*
 * Purpose: Declares the module ID enum and configured sentinel without pulling settings types.
 * Ownership: Pure enum and macro definitions sourced from config/settings.def.
 * Threading: Safe across threads as compile-time constants only.
 * Lifetime: Compile-time definitions only.
 * Related: config/settings.def, config/ps_settings.h, ui/ps_ui_util.h
 */
#ifndef PS_MODULES_H
#define PS_MODULES_H

#ifndef PS_MODULES
#include "config/settings.def"
#endif

typedef enum ps_module_id {
#define X(id, key, section, def) PS_MODULE_##id,
    PS_MODULES(X)
#undef X
        PS_MODULE_COUNT
} ps_module_id;

/* UI model sentinel distinguishes explicit all-off settings from legacy mock models. */
#define PS_MODULE_CONFIGURED (1u << PS_MODULE_COUNT)

#endif /* PS_MODULES_H */
