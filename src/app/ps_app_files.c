/*
 * Purpose: Fetches gcode lists, metadata, and PNG thumbnails without blocking.
 * Ownership: Owns the async job, response buffer, parsed list, and metadata memo.
 * Threading: Single-threaded; called from the runtime poll loop only.
 * Lifetime: One request at a time; close() aborts and frees the fd.
 * Related: app/ps_app_files.h, net/ps_files_net.h, ui/ps_ui_util.h.
 */
#include "app/ps_app_files.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/ps_time.h"
#include "net/ps_files_net.h"
#include "net/ps_session.h"
#include "ui/ps_ui_util.h"

#define PS_FILES_LIST_PATH "/server/files/list?root=gcodes"
#define PS_FILES_REFRESH_MS 15000
#define PS_FILES_RETRY_MS 2000
#define PS_FILES_META_GAP_MS 150
#define PS_FILES_CURRENT_RETRY_MS 60000
#define PS_FILES_HISTORY_REFRESH_MS 30000
#define PS_FILES_HISTORY_RETRY_MS 15000
#define PS_FILES_QUEUE_REFRESH_MS 5000
#define PS_FILES_QUEUE_RETRY_MS 3000
#define PS_FILES_MM_TO_G 0.003f

static uint32_t path_hash(const char *text) {
    uint32_t hash = 2166136261u;
    while (text != NULL && *text != '\0') {
        hash ^= (uint8_t)*text++;
        hash *= 16777619u;
    }
    return hash;
}

static uint16_t visible_count(const ps_app_files *files) {
    uint16_t count = files->list.visible_count;
    return count > PS_UI_FILES_MAX ? PS_UI_FILES_MAX : count;
}

static const char *row_thumb(const ps_app_files *files, uint16_t index,
                             const ps_file_entry *entry) {
    if (index < PS_UI_FILES_MAX && files->thumbs[index][0] != '\0')
        return files->thumbs[index];
    return entry->thumbnail;
}

static void copy_files(ps_app_files *files, ps_ui_model *model) {
    uint16_t count = visible_count(files);
    uint16_t index;
    memset(model->files, 0, sizeof(model->files));
    for (index = 0; index < count; index++) {
        const ps_file_entry *entry = ps_files_at(&files->list, index);
        ps_ui_file *target = &model->files[index];
        if (entry == NULL)
            break;
        snprintf(target->name, sizeof(target->name), "%s", entry->name);
        snprintf(target->path, sizeof(target->path), "%s", entry->path);
        snprintf(target->thumbnail, sizeof(target->thumbnail), "%s",
                 row_thumb(files, index, entry));
        snprintf(target->filament_type, sizeof(target->filament_type), "%s", entry->filament_type);
        target->size = entry->size;
        target->modified = entry->modified;
        target->minutes = entry->estimated_s / 60u;
        target->grams = entry->filament_g;
    }
    model->file_count = (uint8_t)count;
}

static void copy_current(const ps_app_files *files, ps_ui_model *model) {
    if (!files->current_valid)
        return;
    model->current_estimated_s = files->current_estimated_s;
    model->current_filament_g = files->current_filament_g;
    model->current_meta_valid = true;
    snprintf(model->current_thumbnail, sizeof(model->current_thumbnail), "%s",
             files->current_thumb);
}

static uint16_t visible_history_count(const ps_app_files *files) {
    uint16_t count = files->history.count;
    return count > PS_UI_HISTORY_MAX ? PS_UI_HISTORY_MAX : count;
}

static void copy_history(const ps_app_files *files, ps_ui_model *model) {
    uint16_t count = visible_history_count(files);
    memset(model->history, 0, sizeof(model->history));
    for (uint16_t index = 0; index < count; index++) {
        const ps_history_entry *entry = &files->history.entries[index];
        ps_ui_history_item *target = &model->history[index];
        snprintf(target->name, sizeof(target->name), "%s", entry->name);
        snprintf(target->status, sizeof(target->status), "%s", entry->status);
        target->minutes = entry->duration_s / 60u;
        target->grams = entry->filament_mm * PS_FILES_MM_TO_G;
    }
    model->history_count = (uint8_t)count;
}

static bool same_history(const ps_app_files *files, const ps_ui_model *model) {
    uint16_t count = visible_history_count(files);
    if (model->history_count != count)
        return false;
    for (uint16_t index = 0; index < count; index++) {
        const ps_history_entry *entry = &files->history.entries[index];
        const ps_ui_history_item *item = &model->history[index];
        if (strcmp(entry->name, item->name) != 0 || strcmp(entry->status, item->status) != 0 ||
            entry->duration_s / 60u != item->minutes ||
            entry->filament_mm * PS_FILES_MM_TO_G != item->grams) {
            return false;
        }
    }
    return true;
}

static uint16_t queue_visible(const ps_job_queue *queue) {
    return queue->count > PS_UI_QUEUE_MAX ? PS_UI_QUEUE_MAX : queue->count;
}

static void copy_queue(const ps_job_queue *queue, ps_ui_model *model) {
    uint16_t count = queue_visible(queue);
    memset(model->queue, 0, sizeof(model->queue));
    for (uint16_t index = 0; index < count; index++) {
        ps_ui_queue_item *target = &model->queue[index];
        snprintf(target->name, sizeof(target->name), "%s", queue->entries[index].name);
        target->minutes = queue->entries[index].estimated_s / 60u;
    }
    model->queue_count = (uint8_t)count;
}

static bool same_queue(const ps_job_queue *queue, const ps_ui_model *model) {
    uint16_t count = queue_visible(queue);
    if (model->queue_count != count)
        return false;
    for (uint16_t index = 0; index < count; index++) {
        const ps_queue_entry *entry = &queue->entries[index];
        const ps_ui_queue_item *item = &model->queue[index];
        if (strcmp(entry->name, item->name) != 0 || entry->estimated_s / 60u != item->minutes)
            return false;
    }
    return true;
}

static bool queue_allowed(const ps_ui_model *model) {
    if (model == NULL)
        return false;
    if (model->caps.flags != 0 && (model->caps.flags & PS_CAP_JOB_QUEUE) == 0)
        return false;
    if (model->modules != 0 && (model->modules & (1u << PS_MODULE_JOB_QUEUE)) == 0)
        return false;
    return true;
}

static bool drop_queue(ps_app_files *files, ps_ui_model *model) {
    bool changed = files->have_queue || model->queue_count != 0;
    ps_job_queue_clear(&files->queue);
    files->have_queue = false;
    if (changed) {
        memset(model->queue, 0, sizeof(model->queue));
        model->queue_count = 0;
    }
    return changed;
}

static bool same_files(const ps_app_files *files, const ps_ui_model *model) {
    uint16_t count = visible_count(files);
    uint16_t index;
    if (model->file_count != count)
        return false;
    for (index = 0; index < count; index++) {
        const ps_file_entry *entry = ps_files_at(&files->list, index);
        const ps_ui_file *file = &model->files[index];
        if (entry == NULL || strcmp(entry->name, file->name) != 0 ||
            strcmp(entry->path, file->path) != 0 ||
            strcmp(row_thumb(files, index, entry), file->thumbnail) != 0 ||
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
    if (ps_http_async_begin(&files->job, &files->url, PS_FILES_LIST_PATH, files->token,
                            &timeouts) != PS_OK) {
        files->next_list_ms = now + PS_FILES_RETRY_MS;
        return;
    }
    files->kind = PS_APP_FILES_LIST;
}

static bool start_history(ps_app_files *files, int64_t now) {
    char request[64];
    ps_http_timeouts timeouts;
    snprintf(request, sizeof(request), "/server/history/list?limit=%u",
             (unsigned)PS_UI_HISTORY_MAX);
    ps_http_timeouts_default(&timeouts);
    if (ps_http_async_begin(&files->job, &files->url, request, files->token, &timeouts) != PS_OK) {
        files->next_history_ms = now + PS_FILES_HISTORY_RETRY_MS;
        return false;
    }
    files->kind = PS_APP_FILES_HISTORY;
    return true;
}

static bool start_queue(ps_app_files *files, int64_t now) {
    ps_http_timeouts timeouts;
    ps_http_timeouts_default(&timeouts);
    if (ps_http_async_begin(&files->job, &files->url, "/server/job_queue/status", files->token,
                            &timeouts) != PS_OK) {
        files->next_queue_ms = now + PS_FILES_QUEUE_RETRY_MS;
        return false;
    }
    files->kind = PS_APP_FILES_QUEUE;
    return true;
}

static bool start_meta(ps_app_files *files, const char *path, uint16_t index, bool is_current,
                       int64_t now) {
    char request[PS_HTTP_MAX_PATH];
    ps_http_timeouts timeouts;
    if (ps_files_metadata_path(path, request, sizeof(request)) != PS_OK)
        return false;
    snprintf(files->meta_path, sizeof(files->meta_path), "%s", path);
    files->meta_index = index;
    files->meta_current = is_current;
    ps_http_timeouts_default(&timeouts);
    if (ps_http_async_begin(&files->job, &files->url, request, files->token, &timeouts) != PS_OK) {
        files->next_meta_ms = now + PS_FILES_RETRY_MS;
        return false;
    }
    files->kind = PS_APP_FILES_META;
    return true;
}

static bool start_thumb(ps_app_files *files, const char *relative, bool is_current, int64_t now) {
    char request[PS_HTTP_MAX_PATH];
    ps_http_timeouts timeouts;
    snprintf(files->thumb_key, sizeof(files->thumb_key), "%s", relative);
    if (ps_files_thumbnail_path(relative, request, sizeof(request)) != PS_OK) {
        files->next_meta_ms = now + PS_FILES_RETRY_MS;
        return false;
    }
    ps_http_timeouts_default(&timeouts);
    if (ps_http_async_begin(&files->job, &files->url, request, files->token, &timeouts) != PS_OK) {
        files->next_meta_ms = now + PS_FILES_RETRY_MS;
        return false;
    }
    files->meta_current = is_current;
    files->kind = PS_APP_FILES_THUMB;
    return true;
}

static bool path_matches(const char *path, const char *name, const char *want) {
    return want[0] != '\0' && (strcmp(path, want) == 0 || strcmp(name, want) == 0 ||
                               strcmp(path[0] == '/' ? path + 1 : path, want) == 0);
}

static bool start_current(ps_app_files *files, const ps_ui_model *model, int64_t now) {
    const char *name = model->snap.filename;
    if (name[0] == '\0')
        return false;
    if (files->current_valid && files->current_hash == path_hash(name))
        return false;
    if (now < files->next_current_ms)
        return false;
    uint16_t index = 0xFFFFu;
    uint16_t count = visible_count(files);
    for (uint16_t i = 0; i < count; i++) {
        const ps_file_entry *entry = ps_files_at(&files->list, i);
        if (entry != NULL && path_matches(entry->path, entry->name, name)) {
            index = i;
            break;
        }
    }
    return start_meta(files, name, index, true, now);
}

static bool start_next_meta(ps_app_files *files, int64_t now) {
    uint16_t count = visible_count(files);
    if (!files->thumbnails || files->list.visible_count == 0)
        return false;
    if (now < files->next_meta_ms)
        return false;
    for (uint16_t i = 0; i < count; i++) {
        const ps_file_entry *entry;
        if ((files->meta_done & (1u << i)) != 0)
            continue;
        entry = ps_files_at(&files->list, i);
        if (entry == NULL || entry->path[0] == '\0')
            continue;
        return start_meta(files, entry->path, i, false, now);
    }
    return false;
}

static void list_done(ps_app_files *files, ps_ui_model *model, int64_t now) {
    if (ps_parse_file_list(files->response.body, files->response.body_length, &files->list) ==
        PS_OK) {
        uint16_t count;
        ps_files_apply(&files->list, "", PS_FILE_SORT_NEWEST);
        count = visible_count(files);
        for (uint16_t i = 0; i < count; i++) {
            const ps_file_entry *entry = ps_files_at(&files->list, i);
            uint32_t hash = entry != NULL ? path_hash(entry->path) : 0;
            if (hash != files->path_hash[i]) {
                files->path_hash[i] = hash;
                files->meta_done &= (uint16_t)~(1u << i);
                files->thumbs[i][0] = '\0';
            }
        }
        files->have_list = true;
        (void)model;
    }
    files->next_list_ms = now + PS_FILES_REFRESH_MS;
}

static bool finish_meta(ps_app_files *files, ps_ui_model *model, int64_t now) {
    ps_file_entry meta;
    memset(&meta, 0, sizeof(meta));
    if (ps_parse_file_metadata(files->response.body, files->response.body_length, &meta) != PS_OK) {
        if (files->meta_current)
            files->next_current_ms = now + PS_FILES_CURRENT_RETRY_MS;
        else if (files->meta_index < PS_UI_FILES_MAX)
            files->meta_done |= (uint16_t)(1u << files->meta_index);
        files->next_meta_ms = now + PS_FILES_RETRY_MS;
        return false;
    }
    files->meta_estimated_s = meta.estimated_s;
    files->meta_filament_g = meta.filament_g;
    snprintf(files->thumb_key, sizeof(files->thumb_key), "%s", meta.thumbnail);
    if (files->meta_index < files->list.visible_count && files->meta_index < PS_UI_FILES_MAX) {
        ps_file_entry *row = &files->list.entries[files->list.visible[files->meta_index]];
        row->estimated_s = meta.estimated_s;
        row->filament_g = meta.filament_g;
        if (meta.filament_type[0] != '\0')
            snprintf(row->filament_type, sizeof(row->filament_type), "%s", meta.filament_type);
    }
    if (files->meta_current) {
        files->current_valid = true;
        files->current_hash = path_hash(model->snap.filename);
        files->current_estimated_s = meta.estimated_s;
        files->current_filament_g = meta.filament_g;
        snprintf(files->current_thumb, sizeof(files->current_thumb), "%s", meta.thumbnail);
    }
    if (files->meta_index < PS_UI_FILES_MAX)
        files->thumbs[files->meta_index][0] = '\0';
    if (meta.thumbnail[0] == '\0') {
        if (files->meta_index < PS_UI_FILES_MAX)
            files->meta_done |= (uint16_t)(1u << files->meta_index);
        files->next_meta_ms = now + PS_FILES_META_GAP_MS;
        return true;
    }
    if (!start_thumb(files, meta.thumbnail, files->meta_current, now)) {
        files->next_meta_ms = now + PS_FILES_META_GAP_MS;
        return true;
    }
    return true;
}

static bool finish_history(ps_app_files *files, int64_t now) {
    ps_history parsed;
    if (ps_parse_history(files->response.body, files->response.body_length, &parsed) != PS_OK) {
        files->next_history_ms = now + PS_FILES_HISTORY_RETRY_MS;
        return false;
    }
    files->history = parsed;
    files->have_history = parsed.available;
    files->next_history_ms = now + PS_FILES_HISTORY_REFRESH_MS;
    return parsed.available;
}

static bool finish_queue(ps_app_files *files, ps_ui_model *model, int64_t now) {
    ps_job_queue parsed;
    bool changed;
    if (ps_parse_job_queue(files->response.body, files->response.body_length, &parsed) != PS_OK) {
        files->next_queue_ms = now + PS_FILES_QUEUE_RETRY_MS;
        return false;
    }
    changed = !same_queue(&parsed, model);
    files->queue = parsed;
    files->have_queue = true;
    files->next_queue_ms = now + PS_FILES_QUEUE_REFRESH_MS;
    if (changed)
        copy_queue(&parsed, model);
    return changed;
}

static bool finish_thumb(ps_app_files *files, ps_ui_model *model, int64_t now) {
    bool changed = false;
    (void)model;
    if (ps_thumb_cache_put_png(ps_ui_thumb_cache(), files->thumb_key,
                               (const uint8_t *)files->response.body,
                               files->response.body_length) == PS_OK) {
        changed = true;
        if (files->meta_index < PS_UI_FILES_MAX) {
            snprintf(files->thumbs[files->meta_index], sizeof(files->thumbs[files->meta_index]),
                     "%s", files->thumb_key);
            files->meta_done |= (uint16_t)(1u << files->meta_index);
        }
        if (files->meta_current)
            snprintf(files->current_thumb, sizeof(files->current_thumb), "%s", files->thumb_key);
        files->next_meta_ms = now;
    } else {
        if (files->meta_index < PS_UI_FILES_MAX)
            files->meta_done |= (uint16_t)(1u << files->meta_index);
        files->next_meta_ms = now + PS_FILES_RETRY_MS;
    }
    return changed;
}

void ps_app_files_init(ps_app_files *files, const ps_app_options *options, bool allow) {
    const char *token = getenv("PICOSCREEN_MOONRAKER_TOKEN");
    uint16_t index;
    if (files == NULL || options == NULL)
        return;
    ps_http_async_reset(&files->job);
    ps_http_response_reset(&files->response);
    files->url.host[0] = '\0';
    files->url.port = 0;
    files->url.tls = false;
    files->token[0] = '\0';
    ps_files_init(&files->list);
    ps_history_init(&files->history);
    ps_job_queue_init(&files->queue);
    for (index = 0; index < PS_UI_FILES_MAX; index++) {
        files->thumbs[index][0] = '\0';
        files->path_hash[index] = 0;
    }
    files->meta_done = 0;
    files->meta_path[0] = '\0';
    files->meta_thumb[0] = '\0';
    files->thumb_key[0] = '\0';
    files->meta_estimated_s = 0;
    files->meta_filament_g = 0.0f;
    files->meta_index = 0;
    files->meta_current = false;
    files->list_busy = false;
    files->current_key[0] = '\0';
    files->current_thumb[0] = '\0';
    files->current_hash = 0;
    files->current_estimated_s = 0;
    files->current_filament_g = 0.0f;
    files->current_valid = false;
    files->next_list_ms = 0;
    files->next_meta_ms = 0;
    files->next_current_ms = 0;
    files->next_history_ms = 0;
    files->next_queue_ms = 0;
    files->thumb_index = 0;
    files->kind = PS_APP_FILES_IDLE;
    files->have_list = false;
    files->have_history = false;
    files->have_queue = false;
    files->enabled = false;
    files->thumbnails = ps_setting_get_bool(&options->settings, PS_SET_THUMBNAILS);
    if (!allow || options->url[0] == '\0' || ps_url_parse(options->url, &files->url) != PS_OK ||
        !ps_url_supported_host(files->url.host))
        return;
    if (token != NULL)
        snprintf(files->token, sizeof(files->token), "%s", token);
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
    bool changed = false;
    if (files->have_list) {
        copy_files(files, model);
        changed = true;
    }
    if (files->current_valid) {
        copy_current(files, model);
        changed = true;
    }
    if (files->have_history) {
        copy_history(files, model);
        changed = true;
    }
    if (files->have_queue) {
        copy_queue(&files->queue, model);
        changed = true;
    }
    return changed;
}

void ps_app_files_note_dirty(ps_app_files *files, uint32_t dirty) {
    if (files == NULL)
        return;
    if (dirty & PS_SESSION_DIRTY_FILES)
        files->next_list_ms = 0;
    if (dirty & PS_SESSION_DIRTY_HISTORY)
        files->next_history_ms = 0;
    if (dirty & PS_SESSION_DIRTY_QUEUE)
        files->next_queue_ms = 0;
}

bool ps_app_files_step(ps_app_files *files, ps_ui_model *model, bool live, int64_t now) {
    bool changed = false;
    if (!files->enabled)
        return false;
    if (ps_http_async_active(&files->job)) {
        uint8_t completed = files->kind;
        if (!ps_http_async_step(&files->job, &files->response))
            return false;
        if (ps_http_async_error(&files->job) == PS_OK) {
            if (files->kind == PS_APP_FILES_LIST) {
                list_done(files, model, now);
                changed = !same_files(files, model);
                if (changed)
                    copy_files(files, model);
            } else if (files->kind == PS_APP_FILES_META) {
                changed = finish_meta(files, model, now);
                if (changed) {
                    copy_files(files, model);
                    copy_current(files, model);
                }
            } else if (files->kind == PS_APP_FILES_THUMB) {
                changed = finish_thumb(files, model, now);
                if (changed) {
                    copy_files(files, model);
                    copy_current(files, model);
                }
            } else if (files->kind == PS_APP_FILES_HISTORY) {
                changed = finish_history(files, now) && !same_history(files, model);
                if (changed)
                    copy_history(files, model);
            } else if (files->kind == PS_APP_FILES_QUEUE) {
                changed = finish_queue(files, model, now);
            }
        } else if (files->kind == PS_APP_FILES_LIST) {
            files->next_list_ms = now + PS_FILES_RETRY_MS;
        } else if (files->kind == PS_APP_FILES_META) {
            if (files->meta_current)
                files->next_current_ms = now + PS_FILES_CURRENT_RETRY_MS;
            else if (files->meta_index < PS_UI_FILES_MAX)
                files->meta_done |= (uint16_t)(1u << files->meta_index);
            files->next_meta_ms = now + PS_FILES_RETRY_MS;
        } else if (files->kind == PS_APP_FILES_HISTORY) {
            files->next_history_ms = now + PS_FILES_HISTORY_RETRY_MS;
        } else if (files->kind == PS_APP_FILES_QUEUE) {
            files->next_queue_ms = now + PS_FILES_QUEUE_RETRY_MS;
        } else {
            if (files->meta_index < PS_UI_FILES_MAX)
                files->meta_done |= (uint16_t)(1u << files->meta_index);
            files->next_meta_ms = now + PS_FILES_RETRY_MS;
        }
        if (files->kind == completed) {
            ps_http_async_abort(&files->job);
            files->kind = PS_APP_FILES_IDLE;
        }
        return changed;
    }
    if (!live)
        return false;
    if (!files->have_list || now >= files->next_list_ms) {
        start_list(files, now);
        return false;
    }
    {
        bool history_allowed = model->caps.flags == 0 || (model->caps.flags & PS_CAP_HISTORY) != 0;
        if (history_allowed && now >= files->next_history_ms && start_history(files, now))
            return false;
    }
    if (start_current(files, model, now))
        return false;
    if (queue_allowed(model)) {
        if (now >= files->next_queue_ms && start_queue(files, now))
            return false;
    } else if (drop_queue(files, model)) {
        return true;
    }
    start_next_meta(files, now);
    return false;
}

void ps_app_files_close(ps_app_files *files) {
    ps_http_async_abort(&files->job);
}
