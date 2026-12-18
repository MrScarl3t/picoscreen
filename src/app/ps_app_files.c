/*
 * Purpose: Fetches gcode lists, metadata, and PNG thumbnails without blocking.
 * Ownership: Owns the async job, response buffer, parsed list, and metadata memo.
 * Threading: Single-threaded; called from the runtime poll loop only.
 * Lifetime: One request at a time; close() aborts and frees the fd.
 * Related: app/ps_app_files.h, net/ps_files_net.h, ui/ps_ui_util.h.
 */
#include "app/ps_app_files.h"

#include <inttypes.h>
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

/* Cache keys stay unique across file versions and printer client resets. */
static uint64_t thumb_serial;

static uint16_t visible_count(const ps_app_files *files) {
    uint16_t count = files->list.visible_count;
    return count > PS_UI_FILES_MAX ? PS_UI_FILES_MAX : count;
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
                 model->thumbnails ? entry->thumbnail : "");
        snprintf(target->filament_type, sizeof(target->filament_type), "%s", entry->filament_type);
        target->size = entry->size;
        target->modified = entry->modified;
        target->minutes = entry->estimated_s / 60u;
        target->grams = entry->filament_g;
    }
    model->file_count = (uint8_t)count;
}

static const char *current_name(const ps_ui_model *model) {
    return model->snap.state == PS_PRINT_STANDBY ? "" : model->snap.filename;
}

static bool copy_current(const ps_app_files *files, ps_ui_model *model) {
    bool valid = files->current_valid && strcmp(files->current_key, current_name(model)) == 0;
    uint32_t estimated = valid ? files->current_estimated_s : 0;
    float grams = valid ? files->current_filament_g : 0.0f;
    const char *thumb = valid && model->thumbnails ? files->current_thumb : "";
    bool changed = model->current_meta_valid != valid || model->current_estimated_s != estimated ||
                   model->current_filament_g != grams || strcmp(model->current_thumbnail, thumb);
    model->current_estimated_s = estimated;
    model->current_filament_g = grams;
    model->current_meta_valid = valid;
    snprintf(model->current_thumbnail, sizeof(model->current_thumbnail), "%s", thumb);
    return changed;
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
            strcmp(model->thumbnails ? entry->thumbnail : "", file->thumbnail) != 0 ||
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
    snprintf(files->thumb_key, sizeof(files->thumb_key), "file-thumb-%" PRIu64, ++thumb_serial);
    files->kind = PS_APP_FILES_THUMB;
    return true;
}

static bool start_current(ps_app_files *files, int64_t now) {
    const char *name = files->current_key;
    if (name[0] == '\0' || now < files->next_current_ms)
        return false;
    if (files->current_valid) {
        if (!files->thumbnails || files->current_relative[0] == '\0' ||
            files->current_thumb[0] != '\0')
            return false;
        files->meta_index = UINT16_MAX;
        snprintf(files->meta_path, sizeof(files->meta_path), "%s", name);
        if (start_thumb(files, files->current_relative, true, now))
            return true;
        files->next_current_ms = now + PS_FILES_CURRENT_RETRY_MS;
        return false;
    }
    uint16_t index = UINT16_MAX;
    uint16_t count = visible_count(files);
    for (uint16_t i = 0; i < count; i++) {
        const ps_file_entry *entry = ps_files_at(&files->list, i);
        if (entry != NULL && strcmp(entry->path, name) == 0) {
            index = i;
            break;
        }
    }
    if (start_meta(files, name, index, true, now))
        return true;
    files->next_current_ms = now + PS_FILES_CURRENT_RETRY_MS;
    return false;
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

static void list_done(ps_app_files *files, int64_t now) {
    ps_file_entry old[PS_UI_FILES_MAX];
    uint16_t old_count = visible_count(files);
    uint16_t old_done = files->meta_done;
    for (uint16_t i = 0; i < old_count; i++)
        old[i] = *ps_files_at(&files->list, i);
    if (ps_parse_file_list(files->response.body, files->response.body_length, &files->list) !=
        PS_OK) {
        files->next_list_ms = now + PS_FILES_RETRY_MS;
        return;
    }
    ps_files_apply(&files->list, "", PS_FILE_SORT_NEWEST);
    files->meta_done = 0;
    for (uint16_t i = 0; i < visible_count(files); i++) {
        ps_file_entry *row = &files->list.entries[files->list.visible[i]];
        for (uint16_t j = 0; j < old_count; j++) {
            const ps_file_entry *previous = &old[j];
            if (row->size != previous->size || row->modified != previous->modified ||
                strcmp(row->path, previous->path) != 0)
                continue;
            row->estimated_s = previous->estimated_s;
            row->filament_mm = previous->filament_mm;
            row->filament_g = previous->filament_g;
            memcpy(row->filament_type, previous->filament_type, sizeof(row->filament_type));
            memcpy(row->thumbnail, previous->thumbnail, sizeof(row->thumbnail));
            if ((old_done & (1u << j)) != 0)
                files->meta_done |= (uint16_t)(1u << i);
            break;
        }
    }
    files->have_list = true;
    files->next_list_ms = now + PS_FILES_REFRESH_MS;
}

static ps_file_entry *meta_row(ps_app_files *files) {
    if (files->meta_index >= visible_count(files))
        return NULL;
    ps_file_entry *row = &files->list.entries[files->list.visible[files->meta_index]];
    return strcmp(row->path, files->meta_path) == 0 ? row : NULL;
}

static void mark_meta_done(ps_app_files *files) {
    if (meta_row(files) != NULL)
        files->meta_done |= (uint16_t)(1u << files->meta_index);
}

static bool finish_meta(ps_app_files *files, int64_t now) {
    ps_file_entry meta;
    ps_file_entry *row = meta_row(files);
    memset(&meta, 0, sizeof(meta));
    if (ps_parse_file_metadata(files->response.body, files->response.body_length, &meta) != PS_OK) {
        if (files->meta_current)
            files->next_current_ms = now + PS_FILES_CURRENT_RETRY_MS;
        else
            mark_meta_done(files);
        files->next_meta_ms = now + PS_FILES_RETRY_MS;
        return false;
    }
    if (row != NULL) {
        row->estimated_s = meta.estimated_s;
        row->filament_mm = meta.filament_mm;
        row->filament_g = meta.filament_g;
        memcpy(row->filament_type, meta.filament_type, sizeof(row->filament_type));
    }
    if (files->meta_current) {
        files->current_valid = true;
        files->current_estimated_s = meta.estimated_s;
        files->current_filament_g = meta.filament_g;
        memcpy(files->current_relative, meta.thumbnail, sizeof(files->current_relative));
    }
    if (meta.thumbnail[0] == '\0') {
        mark_meta_done(files);
    } else if (files->thumbnails && start_thumb(files, meta.thumbnail, files->meta_current, now)) {
        return true;
    }
    files->next_meta_ms = now + PS_FILES_META_GAP_MS;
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

static void thumb_failed(ps_app_files *files, int64_t now) {
    mark_meta_done(files);
    if (files->meta_current)
        files->next_current_ms = now + PS_FILES_CURRENT_RETRY_MS;
    files->next_meta_ms = now + PS_FILES_RETRY_MS;
}

static bool finish_thumb(ps_app_files *files, int64_t now) {
    if (ps_thumb_cache_put_png(ps_ui_thumb_cache(), files->thumb_key,
                               (const uint8_t *)files->response.body,
                               files->response.body_length) != PS_OK) {
        thumb_failed(files, now);
        return false;
    }
    ps_file_entry *row = meta_row(files);
    if (row != NULL)
        memcpy(row->thumbnail, files->thumb_key, sizeof(row->thumbnail));
    mark_meta_done(files);
    if (files->meta_current) {
        memcpy(files->current_thumb, files->thumb_key, sizeof(files->current_thumb));
    }
    files->next_meta_ms = now;
    return true;
}

void ps_app_files_init(ps_app_files *files, const ps_app_options *options, bool allow) {
    const char *token = getenv("PICOSCREEN_MOONRAKER_TOKEN");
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
    files->meta_done = 0;
    files->meta_path[0] = '\0';
    files->thumb_key[0] = '\0';
    files->meta_index = 0;
    files->meta_current = false;
    files->current_key[0] = '\0';
    files->current_thumb[0] = '\0';
    files->current_relative[0] = '\0';
    files->current_estimated_s = 0;
    files->current_filament_g = 0.0f;
    files->current_valid = false;
    files->next_list_ms = 0;
    files->next_meta_ms = 0;
    files->next_current_ms = 0;
    files->next_history_ms = 0;
    files->next_queue_ms = 0;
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
    bool changed = copy_current(files, model);
    if (files->have_list) {
        copy_files(files, model);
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

static void cancel_request(ps_app_files *files) {
    ps_http_async_abort(&files->job);
    files->kind = PS_APP_FILES_IDLE;
}

static void sync_current(ps_app_files *files, const char *name) {
    if (strcmp(files->current_key, name) == 0)
        return;
    if (files->meta_current &&
        (files->kind == PS_APP_FILES_META || files->kind == PS_APP_FILES_THUMB) &&
        strcmp(files->meta_path, name) != 0)
        cancel_request(files);
    snprintf(files->current_key, sizeof(files->current_key), "%s", name);
    files->current_valid = false;
    files->current_relative[0] = '\0';
    files->current_thumb[0] = '\0';
    files->current_estimated_s = 0;
    files->current_filament_g = 0.0f;
    files->next_current_ms = 0;
}

static bool sync_thumbnails(ps_app_files *files, ps_ui_model *model) {
    if (files->thumbnails == model->thumbnails)
        return false;
    files->thumbnails = model->thumbnails;
    if (!files->thumbnails && files->kind == PS_APP_FILES_THUMB)
        cancel_request(files);
    if (files->thumbnails) {
        ps_thumb_view view;
        ps_thumb_cache *cache = ps_ui_thumb_cache();
        for (uint16_t i = 0; i < visible_count(files); i++) {
            ps_file_entry *row = &files->list.entries[files->list.visible[i]];
            if (!ps_thumb_cache_get(cache, row->thumbnail, &view)) {
                row->thumbnail[0] = '\0';
                files->meta_done &= (uint16_t)~(1u << i);
            }
        }
        if (!ps_thumb_cache_get(cache, files->current_thumb, &view))
            files->current_thumb[0] = '\0';
        files->next_meta_ms = 0;
        if (files->current_valid)
            files->next_current_ms = 0;
    }
    if (same_files(files, model))
        return false;
    copy_files(files, model);
    return true;
}

bool ps_app_files_step(ps_app_files *files, ps_ui_model *model, bool live, int64_t now) {
    if (!files->enabled)
        return false;
    sync_current(files, current_name(model));
    bool changed = sync_thumbnails(files, model);
    changed = copy_current(files, model) || changed;
    if (ps_http_async_active(&files->job)) {
        uint8_t completed = files->kind;
        if (!ps_http_async_step(&files->job, &files->response))
            return changed;
        if (ps_http_async_error(&files->job) == PS_OK) {
            if (files->kind == PS_APP_FILES_LIST) {
                list_done(files, now);
                if (!same_files(files, model)) {
                    copy_files(files, model);
                    changed = true;
                }
            } else if (files->kind == PS_APP_FILES_META) {
                if (finish_meta(files, now)) {
                    copy_files(files, model);
                    copy_current(files, model);
                    changed = true;
                }
            } else if (files->kind == PS_APP_FILES_THUMB) {
                if (finish_thumb(files, now)) {
                    copy_files(files, model);
                    copy_current(files, model);
                    changed = true;
                }
            } else if (files->kind == PS_APP_FILES_HISTORY) {
                if (finish_history(files, now) && !same_history(files, model)) {
                    copy_history(files, model);
                    changed = true;
                }
            } else if (files->kind == PS_APP_FILES_QUEUE) {
                changed = finish_queue(files, model, now) || changed;
            }
        } else if (files->kind == PS_APP_FILES_LIST) {
            files->next_list_ms = now + PS_FILES_RETRY_MS;
        } else if (files->kind == PS_APP_FILES_META) {
            if (files->meta_current)
                files->next_current_ms = now + PS_FILES_CURRENT_RETRY_MS;
            else
                mark_meta_done(files);
            files->next_meta_ms = now + PS_FILES_RETRY_MS;
        } else if (files->kind == PS_APP_FILES_HISTORY) {
            files->next_history_ms = now + PS_FILES_HISTORY_RETRY_MS;
        } else if (files->kind == PS_APP_FILES_QUEUE) {
            files->next_queue_ms = now + PS_FILES_QUEUE_RETRY_MS;
        } else {
            thumb_failed(files, now);
        }
        if (files->kind == completed)
            cancel_request(files);
        return changed;
    }
    if (!live)
        return changed;
    if (now >= files->next_list_ms) {
        start_list(files, now);
        return changed;
    }
    {
        bool history_allowed = model->caps.flags == 0 || (model->caps.flags & PS_CAP_HISTORY) != 0;
        if (history_allowed && now >= files->next_history_ms && start_history(files, now))
            return changed;
    }
    if (start_current(files, now))
        return changed;
    if (queue_allowed(model)) {
        if (now >= files->next_queue_ms && start_queue(files, now))
            return changed;
    } else if (drop_queue(files, model)) {
        return true;
    }
    start_next_meta(files, now);
    return changed;
}

void ps_app_files_close(ps_app_files *files) {
    ps_http_async_abort(&files->job);
}
