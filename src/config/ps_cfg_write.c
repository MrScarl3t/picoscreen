#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "config/ps_cfg.h"

#include "core/ps_atomic_dir.h"

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define PS_CFG_SAVE_BUFFER_MAX (PS_CFG_MAX_BYTES + 1)
#define PS_CFG_SAVE_TMP_MAX 272

static const char *WRITE_SECTIONS[] = {
    "theme",  "home",    "ui",    "features", "performance", "connection", "display",
    "macros", "network", "touch", "modules",  "maintenance", "updates"};

static ps_err_t append(char *buffer, size_t capacity, size_t *used, const char *format, ...) {
    va_list args;
    int written;
    size_t remaining;
    if (*used >= capacity) {
        return PS_ERR_TOO_LARGE;
    }
    remaining = capacity - *used;
    va_start(args, format);
    written = vsnprintf(buffer + *used, remaining, format, args);
    va_end(args);
    if (written < 0 || (size_t)written >= remaining) {
        return PS_ERR_TOO_LARGE;
    }
    *used += (size_t)written;
    return PS_OK;
}

static ps_err_t append_setting(char *buffer, size_t capacity, size_t *used,
                               const ps_settings *settings, const ps_setting_meta *meta) {
    const ps_setting_value *value = &settings->values[meta->id];
    if (meta->type == PS_SETTING_BOOL) {
        return append(buffer, capacity, used, "%s: %s\n", meta->key,
                      value->value.boolean ? "true" : "false");
    }
    if (meta->type == PS_SETTING_INT) {
        return append(buffer, capacity, used, "%s: %ld\n", meta->key, (long)value->value.integer);
    }
    if (meta->type == PS_SETTING_DECIMAL) {
        int32_t tenths = value->value.integer;
        if (tenths == 0) {
            return append(buffer, capacity, used, "%s: 0\n", meta->key);
        }
        return append(buffer, capacity, used, "%s: %s%ld.%ld\n", meta->key, tenths < 0 ? "-" : "",
                      labs((long)(tenths / 10)), labs((long)(tenths % 10)));
    }
    if (meta->type == PS_SETTING_COLOR) {
        return append(buffer, capacity, used, "%s: #%06lX\n", meta->key,
                      (unsigned long)value->value.color);
    }
    return append(buffer, capacity, used, "%s: %s\n", meta->key,
                  ps_setting_get_string(settings, meta->id));
}

ps_err_t ps_cfg_write(const ps_settings *settings, char *buffer, size_t capacity,
                      size_t *out_length) {
    size_t section_index;
    size_t setting_index;
    size_t module_index;
    size_t used = 0;
    ps_err_t result = PS_OK;
    if (settings == NULL || buffer == NULL || capacity == 0) {
        return PS_ERR_INVALID;
    }
    if (ps_settings_validate(settings, NULL, 0) != PS_OK) {
        return PS_ERR_INVALID;
    }
    result = append(buffer, capacity, &used, "# PicoScreen UI configuration; not printer.cfg\n");
    for (section_index = 0;
         result == PS_OK && section_index < sizeof(WRITE_SECTIONS) / sizeof(WRITE_SECTIONS[0]);
         section_index++) {
        const char *section = WRITE_SECTIONS[section_index];
        result = append(buffer, capacity, &used, "\n[%s]\n", section);
        if (strcmp(section, "modules") == 0) {
            for (module_index = 0; result == PS_OK && module_index < (size_t)PS_MODULE_COUNT;
                 module_index++) {
                const ps_module_meta *meta = ps_module_meta_at((ps_module_id)module_index);
                result = append(buffer, capacity, &used, "%s: %s\n", meta->key,
                                ps_module_enabled(settings, meta->id) ? "true" : "false");
            }
            continue;
        }
        for (setting_index = 0; result == PS_OK && setting_index < (size_t)PS_SET_COUNT;
             setting_index++) {
            const ps_setting_meta *meta = ps_setting_meta_at((ps_setting_id)setting_index);
            if (strcmp(meta->section, section) == 0) {
                result = append_setting(buffer, capacity, &used, settings, meta);
            }
        }
    }
    if (result != PS_OK) {
        return result;
    }
    if (out_length != NULL) {
        *out_length = used;
    }
    return PS_OK;
}

ps_err_t ps_cfg_save(const char *path, const ps_settings *settings) {
    char *buffer;
    char temporary[PS_CFG_SAVE_TMP_MAX];
    size_t length = 0;
    size_t offset = 0;
    int fd;
    int written;
    ps_err_t result;
    if (path == NULL || path[0] == '\0' || strlen(path) >= 252 || settings == NULL) {
        return PS_ERR_INVALID;
    }
    written = snprintf(temporary, sizeof(temporary), "%s.tmp.XXXXXX", path);
    if (written < 0 || (size_t)written >= sizeof(temporary)) {
        return PS_ERR_INVALID;
    }
    buffer = malloc(PS_CFG_SAVE_BUFFER_MAX);
    if (buffer == NULL)
        return PS_ERR_NOMEM;
    result = ps_cfg_write(settings, buffer, PS_CFG_SAVE_BUFFER_MAX, &length);
    if (result != PS_OK) {
        free(buffer);
        return result;
    }
    fd = ps_atomic_open_temp(temporary);
    if (fd < 0) {
        free(buffer);
        return PS_ERR_IO;
    }
    while (offset < length) {
        ssize_t chunk = write(fd, buffer + offset, length - offset);
        if (chunk < 0) {
            if (errno == EINTR) {
                continue;
            }
            free(buffer);
            (void)close(fd);
            (void)unlink(temporary);
            return PS_ERR_IO;
        }
        if (chunk == 0) {
            free(buffer);
            (void)close(fd);
            (void)unlink(temporary);
            return PS_ERR_IO;
        }
        offset += (size_t)chunk;
    }
    free(buffer);
    if (!ps_atomic_sync_file(fd, path, 0644)) {
        (void)close(fd);
        (void)unlink(temporary);
        return PS_ERR_IO;
    }
    if (close(fd) != 0) {
        (void)unlink(temporary);
        return PS_ERR_IO;
    }
    if (rename(temporary, path) != 0) {
        (void)unlink(temporary);
        return PS_ERR_IO;
    }
    return ps_atomic_sync_parent(path) ? PS_OK : PS_ERR_IO;
}
