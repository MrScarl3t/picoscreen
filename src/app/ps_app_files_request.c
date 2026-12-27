/*
 * Purpose: Starts and completes list, job history, metadata and thumbnail fetches.
 * Ownership: Uses the caller's async job and caches parsed response data.
 * Threading: Single runtime poll-loop owner; one request at a time.
 * Lifetime: Parsed models copy data; serial keys identify cached thumbnails.
 * Related: app/ps_app_files.c, app/ps_app_files_internal.h.
 */
#include "app/ps_app_files_internal.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "net/ps_files_net.h"
#include "ui/ps_ui_util.h"

/* Cache keys stay unique across file versions and printer client resets. */
static uint64_t thumb_serial;

/* Single poll-loop owner: scratch buffers are never used concurrently. */
static union {
    ps_file_entry old_files[PS_UI_FILES_MAX];
    ps_history history;
    ps_job_queue queue;
} s_scratch;

static bool history_equal(const ps_history *a, const ps_history *b) {
    if (a->count != b->count || a->available != b->available || a->truncated != b->truncated) {
        return false;
    }
    for (uint16_t i = 0; i < a->count && i < PS_HISTORY_MAX; i++) {
        const ps_history_entry *x = &a->entries[i];
        const ps_history_entry *y = &b->entries[i];
        if (x->duration_s != y->duration_s || x->filament_mm != y->filament_mm ||
            x->ended != y->ended || strcmp(x->name, y->name) != 0 ||
            strcmp(x->status, y->status) != 0) {
            return false;
        }
    }
    return true;
}

static bool queue_equal(const ps_job_queue *a, const ps_job_queue *b) {
    if (a->count != b->count || a->available != b->available || a->truncated != b->truncated) {
        return false;
    }
    for (uint16_t i = 0; i < a->count && i < PS_QUEUE_MAX; i++) {
        const ps_queue_entry *x = &a->entries[i];
        const ps_queue_entry *y = &b->entries[i];
        if (x->estimated_s != y->estimated_s || x->filament_mm != y->filament_mm ||
            x->added != y->added || strcmp(x->name, y->name) != 0) {
            return false;
        }
    }
    return true;
}

void ps_app_files_start_list(ps_app_files *files, int64_t now) {
    ps_http_timeouts timeouts;
    ps_http_timeouts_default(&timeouts);
    if (ps_http_async_begin(&files->job, &files->url, PS_FILES_LIST_PATH, files->token,
                            &timeouts) != PS_OK) {
        files->list_refresh_pending = true;
        files->next_list_ms = now + PS_FILES_RETRY_MS;
        return;
    }
    files->list_refresh_pending = false;
    files->kind = PS_APP_FILES_LIST;
}

bool ps_app_files_start_history(ps_app_files *files, int64_t now) {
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

bool ps_app_files_start_queue(ps_app_files *files, int64_t now) {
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
    snprintf(files->meta_path, sizeof(files->meta_path), "%s", path);
    files->meta_index = index;
    files->meta_current = is_current;
    if (ps_files_metadata_path(path, request, sizeof(request)) != PS_OK) {
        files->next_meta_ms = now + PS_FILES_RETRY_MS;
        return false;
    }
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
    if (!is_current && files->meta_index == UINT16_MAX)
        ps_ui_job_thumb_key(files->thumb_key, sizeof(files->thumb_key), files->url.host,
                            files->url.port, files->meta_path);
    else
        snprintf(files->thumb_key, sizeof(files->thumb_key), "file-thumb-%" PRIu64, ++thumb_serial);
    files->kind = PS_APP_FILES_THUMB;
    return true;
}

bool ps_app_files_start_job_meta(ps_app_files *files, const char *path, int64_t now) {
    return start_meta(files, path, UINT16_MAX, false, now);
}

bool ps_app_files_start_current(ps_app_files *files, int64_t now) {
    const char *name = files->current_key;
    if (name[0] == '\0' || now < files->next_current_ms)
        return false;
    if (files->current_valid) {
        if (!files->thumbnails || !ps_app_files_thumbs_supported() ||
            files->current_relative[0] == '\0' || files->current_thumb[0] != '\0')
            return false;
        files->meta_index = UINT16_MAX;
        snprintf(files->meta_path, sizeof(files->meta_path), "%s", name);
        if (start_thumb(files, files->current_relative, true, now))
            return true;
        files->next_current_ms = now + PS_FILES_CURRENT_RETRY_MS;
        return false;
    }
    uint16_t index = UINT16_MAX;
    uint16_t count = ps_app_files_visible_count(files);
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

bool ps_app_files_start_next_meta(ps_app_files *files, int64_t now) {
    uint16_t count = ps_app_files_visible_count(files);
    if (!files->thumbnails || files->list.visible_count == 0)
        return false;
    if (now < files->next_meta_ms)
        return false;
    {
        uint16_t start =
            files->meta_index < count ? (uint16_t)((files->meta_index + 1u) % count) : 0;
        for (uint16_t step = 0; step < count; step++) {
            uint16_t i = (uint16_t)((start + step) % count);
            const ps_file_entry *entry;
            if ((files->meta_done & (1u << i)) != 0)
                continue;
            entry = ps_files_at(&files->list, i);
            if (entry == NULL || entry->path[0] == '\0')
                continue;
            if (start_meta(files, entry->path, i, false, now))
                return true;
        }
    }
    return false;
}

void ps_app_files_list_done(ps_app_files *files, int64_t now) {
    uint16_t old_count = ps_app_files_visible_count(files);
    uint16_t old_done = files->meta_done;
    ps_file_entry *old = s_scratch.old_files;
    for (uint16_t i = 0; i < old_count; i++)
        old[i] = *ps_files_at(&files->list, i);
    if (ps_parse_file_list(files->response->body, files->response->body_length, &files->list) !=
        PS_OK) {
        files->list_refresh_pending = true;
        files->next_list_ms = now + PS_FILES_RETRY_MS;
        return;
    }
    ps_files_apply(&files->list, "", PS_FILE_SORT_NEWEST);
    files->meta_done = 0;
    for (uint16_t i = 0; i < ps_app_files_visible_count(files); i++) {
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
    if (!files->list_refresh_pending)
        files->next_list_ms = now + PS_FILES_REFRESH_MS;
}

static ps_file_entry *meta_row(ps_app_files *files) {
    if (files->meta_index >= ps_app_files_visible_count(files))
        return NULL;
    ps_file_entry *row = &files->list.entries[files->list.visible[files->meta_index]];
    return strcmp(row->path, files->meta_path) == 0 ? row : NULL;
}

void ps_app_files_mark_meta_done(ps_app_files *files) {
    if (meta_row(files) != NULL)
        files->meta_done |= (uint16_t)(1u << files->meta_index);
}

bool ps_app_files_finish_meta(ps_app_files *files, int64_t now) {
    ps_file_entry meta;
    ps_file_entry *row = meta_row(files);
    memset(&meta, 0, sizeof(meta));
    if (ps_parse_file_metadata(files->response->body, files->response->body_length, &meta) !=
        PS_OK) {
        if (files->meta_current)
            files->next_current_ms = now + PS_FILES_CURRENT_RETRY_MS;
        else if (row != NULL)
            files->meta_done &= (uint16_t)(~(1u << files->meta_index));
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
    if (meta.thumbnail[0] == '\0' || !files->thumbnails || !ps_app_files_thumbs_supported()) {
        ps_app_files_mark_meta_done(files);
        files->next_meta_ms = now + PS_FILES_META_GAP_MS;
        return true;
    }
    if (start_thumb(files, meta.thumbnail, files->meta_current, now))
        return true;
    if (files->meta_current)
        files->next_current_ms = now + PS_FILES_CURRENT_RETRY_MS;
    return false;
}

bool ps_app_files_finish_history(ps_app_files *files, int64_t now) {
    ps_history *parsed = &s_scratch.history;
    if (ps_parse_history(files->response->body, files->response->body_length, parsed) != PS_OK) {
        files->next_history_ms = now + PS_FILES_HISTORY_RETRY_MS;
        return false;
    }
    if (!files->have_history || !history_equal(parsed, &files->history)) {
        files->history = *parsed;
    }
    files->have_history = files->history.available;
    files->next_history_ms = now + PS_FILES_HISTORY_REFRESH_MS;
    return files->have_history;
}

bool ps_app_files_finish_queue(ps_app_files *files, ps_ui_model *model, int64_t now) {
    ps_job_queue *parsed = &s_scratch.queue;
    if (ps_parse_job_queue(files->response->body, files->response->body_length, parsed) != PS_OK) {
        files->next_queue_ms = now + PS_FILES_QUEUE_RETRY_MS;
        return false;
    }
    bool changed = !ps_app_files_same_queue(parsed, model);
    if (!files->have_queue || changed || !queue_equal(parsed, &files->queue)) {
        files->queue = *parsed;
    }
    files->have_queue = true;
    files->next_queue_ms = now + PS_FILES_QUEUE_REFRESH_MS;
    if (changed)
        ps_app_files_copy_queue(&files->queue, model);
    return changed;
}

void ps_app_files_thumb_failed(ps_app_files *files, int64_t now) {
    if (meta_row(files) != NULL)
        files->meta_done &= (uint16_t)(~(1u << files->meta_index));
    if (files->meta_current)
        files->next_current_ms = now + PS_FILES_CURRENT_RETRY_MS;
    files->next_meta_ms = now + PS_FILES_RETRY_MS;
}

bool ps_app_files_finish_thumb(ps_app_files *files, int64_t now) {
    if (ps_thumb_cache_put_png(ps_ui_thumb_cache(), files->thumb_key,
                               (const uint8_t *)files->response->body,
                               files->response->body_length) != PS_OK) {
        ps_app_files_thumb_failed(files, now);
        return false;
    }
    ps_file_entry *row = meta_row(files);
    if (row != NULL)
        memcpy(row->thumbnail, files->thumb_key, sizeof(row->thumbnail));
    ps_app_files_mark_meta_done(files);
    if (files->meta_current) {
        memcpy(files->current_thumb, files->thumb_key, sizeof(files->current_thumb));
    }
    files->next_meta_ms = now;
    return true;
}
