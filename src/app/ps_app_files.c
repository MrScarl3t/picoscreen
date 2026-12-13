/*
 * Purpose: Fetches gcode file lists and PNG thumbnails without blocking.
 * Ownership: Owns the async job, response buffer, and parsed list.
 * Threading: Single-threaded; called from the runtime poll loop only.
 * Lifetime: One request at a time; close() aborts and frees the fd.
 * Related: app/ps_app_files.h, net/ps_http_async.h, ui/ps_ui_util.h.
 */
#include "app/ps_app_files.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/ps_time.h"
#include "net/ps_files_net.h"
#include "ui/ps_ui_util.h"

#define PS_FILES_LIST_PATH "/server/files/list?root=gcodes"
#define PS_FILES_REFRESH_MS 15000
#define PS_FILES_RETRY_MS 2000

static void copy_files(ps_app_files *files, ps_ui_model *model) {
    uint16_t count = files->list.visible_count;
    uint16_t index;
    memset(model->files, 0, sizeof(model->files));
    if (count > PS_UI_FILES_MAX) {
        count = PS_UI_FILES_MAX;
    }
    for (index = 0; index < count; index++) {
        const ps_file_entry *entry = ps_files_at(&files->list, index);
        ps_ui_file *target = &model->files[index];
        if (entry == NULL) {
            break;
        }
        snprintf(target->name, sizeof(target->name), "%s", entry->name);
        snprintf(target->path, sizeof(target->path), "%s", entry->path);
        snprintf(target->thumbnail, sizeof(target->thumbnail), "%s", entry->thumbnail);
        snprintf(target->filament_type, sizeof(target->filament_type), "%s", entry->filament_type);
        target->size = entry->size;
        target->modified = entry->modified;
        target->minutes = entry->estimated_s / 60u;
        target->grams = entry->filament_g;
    }
    model->file_count = (uint8_t)count;
}

static bool same_files(const ps_app_files *files, const ps_ui_model *model) {
    uint16_t count = files->list.visible_count;
    uint16_t index;
    if (count > PS_UI_FILES_MAX) {
        count = PS_UI_FILES_MAX;
    }
    if (model->file_count != count) {
        return false;
    }
    for (index = 0; index < count; index++) {
        const ps_file_entry *entry = ps_files_at(&files->list, index);
        const ps_ui_file *file = &model->files[index];
        if (entry == NULL || strcmp(entry->name, file->name) != 0 ||
            strcmp(entry->path, file->path) != 0 ||
            strcmp(entry->thumbnail, file->thumbnail) != 0 ||
            strcmp(entry->filament_type, file->filament_type) != 0 || entry->size != file->size ||
            entry->modified != file->modified || entry->estimated_s / 60u != file->minutes ||
            entry->filament_g != file->grams) {
            return false;
        }
    }
    return true;
}

static void start_list(ps_app_files *files, int64_t now) {
    ps_http_timeouts timeouts;
    ps_http_timeouts_default(&timeouts);
    files->list_busy = true;
    if (ps_http_async_begin(&files->job, &files->url, PS_FILES_LIST_PATH, files->token,
                            &timeouts) != PS_OK) {
        files->list_busy = false;
        files->next_list_ms = now + PS_FILES_RETRY_MS;
    }
}

static void start_thumbnail(ps_app_files *files, int64_t now) {
    uint16_t count = files->list.visible_count;
    uint16_t index;
    if (count > PS_UI_FILES_MAX) {
        count = PS_UI_FILES_MAX;
    }
    char encoded[PS_FILE_THUMB_MAX * 3];
    char path[PS_HTTP_MAX_PATH];
    ps_http_timeouts timeouts;
    for (index = 0; index < count; index++) {
        const ps_file_entry *entry = ps_files_at(&files->list, files->thumb_index);
        ps_thumb_view view;
        files->thumb_index = (uint16_t)((files->thumb_index + 1) % (count == 0 ? 1 : count));
        if (entry == NULL || entry->thumbnail[0] == '\0') {
            continue;
        }
        if (ps_thumb_cache_get(ps_ui_thumb_cache(), entry->thumbnail, &view)) {
            continue;
        }
        if (!ps_files_encode(entry->thumbnail, encoded, sizeof(encoded))) {
            continue;
        }
        if (snprintf(path, sizeof(path), "/server/files/gcodes/%s", encoded) >= (int)sizeof(path)) {
            continue;
        }
        snprintf(files->thumb_key, sizeof(files->thumb_key), "%s", entry->thumbnail);
        ps_http_timeouts_default(&timeouts);
        if (ps_http_async_begin(&files->job, &files->url, path, files->token, &timeouts) == PS_OK) {
            return;
        }
        files->next_thumb_ms = now + PS_FILES_RETRY_MS;
        return;
    }
    files->thumb_index = 0;
    files->next_thumb_ms = now + PS_FILES_RETRY_MS;
}

void ps_app_files_init(ps_app_files *files, const ps_app_options *options, bool allow) {
    const char *token = getenv("PICOSCREEN_MOONRAKER_TOKEN");
    if (files == NULL || options == NULL) {
        return;
    }
    memset(files, 0, sizeof(*files));
    files->job.fd = -1;
    if (!allow || options->url[0] == '\0' || ps_url_parse(options->url, &files->url) != PS_OK ||
        !ps_url_supported_host(files->url.host)) {
        return;
    }
    if (token != NULL) {
        snprintf(files->token, sizeof(files->token), "%s", token);
    }
    files->enabled = true;
}

int ps_app_files_fd(const ps_app_files *files) {
    return ps_http_async_active(&files->job) ? files->job.fd : -1;
}

short ps_app_files_events(const ps_app_files *files) {
    return ps_http_async_events(&files->job);
}

int64_t ps_app_files_deadline(const ps_app_files *files) {
    return ps_http_async_deadline(&files->job);
}

bool ps_app_files_reapply(ps_app_files *files, ps_ui_model *model) {
    if (!files->have_list) {
        return false;
    }
    copy_files(files, model);
    return true;
}

bool ps_app_files_step(ps_app_files *files, ps_ui_model *model, bool live, int64_t now) {
    bool changed = false;
    if (!files->enabled) {
        return false;
    }
    if (ps_http_async_active(&files->job)) {
        if (!ps_http_async_step(&files->job, &files->response)) {
            return false;
        }
        if (ps_http_async_error(&files->job) == PS_OK) {
            if (files->list_busy) {
                if (ps_parse_file_list(files->response.body, files->response.body_length,
                                       &files->list) == PS_OK) {
                    ps_files_apply(&files->list, "", PS_FILE_SORT_NEWEST);
                    files->have_list = true;
                    if (!same_files(files, model)) {
                        copy_files(files, model);
                        changed = true;
                    }
                }
                files->list_busy = false;
                files->next_list_ms = now + PS_FILES_REFRESH_MS;
            } else if (files->thumb_key[0] != '\0') {
                if (ps_thumb_cache_put_png(ps_ui_thumb_cache(), files->thumb_key,
                                           (const uint8_t *)files->response.body,
                                           files->response.body_length) == PS_OK) {
                    changed = true;
                    files->next_thumb_ms = now;
                } else {
                    files->next_thumb_ms = now + PS_FILES_RETRY_MS;
                }
            }
        } else if (files->list_busy) {
            files->list_busy = false;
            files->next_list_ms = now + PS_FILES_RETRY_MS;
        } else {
            files->next_thumb_ms = now + PS_FILES_RETRY_MS;
        }
        ps_http_async_abort(&files->job);
        return changed;
    }
    if (!live) {
        return false;
    }
    if (!files->have_list || now >= files->next_list_ms) {
        start_list(files, now);
    } else if (ps_thumb_cache_enabled(ps_ui_thumb_cache()) && now >= files->next_thumb_ms) {
        start_thumbnail(files, now);
    }
    return false;
}

void ps_app_files_close(ps_app_files *files) {
    ps_http_async_abort(&files->job);
}
