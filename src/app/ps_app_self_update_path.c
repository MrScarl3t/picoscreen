#include "app/ps_app_self_update_install.h"

#include <string.h>

bool ps_app_update_absolute_path(const char *path, size_t limit) {
    if (!path || path[0] != '/' || !path[1] || strnlen(path, limit) == limit) {
        return false;
    }
    for (const char *p = path; *p; ++p) {
        if ((unsigned char)*p < 32 || (unsigned char)*p == 127) {
            return false;
        }
    }
    return true;
}

bool ps_app_update_policy_path_valid(const char *path) {
    return ps_app_update_absolute_path(path, PS_POLICY_PATH_MAX);
}
