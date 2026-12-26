/*
 * Purpose: Fetches gcode lists, metadata, and PNG thumbnails without blocking.
 * Ownership: Owns its job and parsed state; borrows app response storage until close.
 * Threading: Single-threaded; called from the runtime poll loop only.
 * Lifetime: One request at a time; close() aborts and frees the fd.
 * Related: app/ps_app_files.h, net/ps_files_net.h, ui/ps_ui_util.h.
 */
#include "app/ps_app_files_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "net/ps_session.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_camera_fetch.h"
#include "ui/screens/ps_print_screens.h"

void ps_app_files_init(ps_app_files *files, const ps_app_options *options, bool allow,
                       ps_http_response *response) {
    const char *token = getenv("PICOSCREEN_MOONRAKER_TOKEN");
    if (files == NULL || options == NULL || response == NULL)
        return;
    ps_camera_fetch_set_printer(NULL, NULL);
    ps_http_async_reset(&files->job);
    files->response = response;
    files->url.host[0] = '\0';
    files->url.port = 0;
    files->url.tls = false;
    files->token[0] = '\0';
    ps_files_init(&files->list);
    ps_history_init(&files->history);
    ps_job_queue_init(&files->queue);
    files->meta_done = 0;
    files->job_meta_done = 0;
    files->jobs_visible = false;
    files->meta_path[0] = '\0';
    files->thumb_key[0] = '\0';
    files->meta_index = UINT16_MAX;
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
    files->list_refresh_pending = true;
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
    ps_camera_fetch_set_printer(&files->url, files->token);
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

void ps_app_files_note_dirty(ps_app_files *files, uint32_t dirty) {
    if (files == NULL)
        return;
    if (dirty & PS_SESSION_DIRTY_FILES) {
        files->list_refresh_pending = true;
        files->next_list_ms = 0;
    }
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
    files->job_meta_done = 0;
    if (!files->thumbnails && files->kind == PS_APP_FILES_THUMB)
        cancel_request(files);
    if (files->thumbnails) {
        ps_thumb_view view;
        ps_thumb_cache *cache = ps_ui_thumb_cache();
        for (uint16_t i = 0; i < ps_app_files_visible_count(files); i++) {
            ps_file_entry *row = &files->list.entries[files->list.visible[i]];
            if (!ps_thumb_cache_get(cache, row->thumbnail, &view)) {
                row->thumbnail[0] = '\0';
                files->meta_done &= (uint16_t)(~(1u << i));
            }
        }
        if (!ps_thumb_cache_get(cache, files->current_thumb, &view))
            files->current_thumb[0] = '\0';
        files->next_meta_ms = 0;
        if (files->current_valid)
            files->next_current_ms = 0;
    }
    if (ps_app_files_same_files(files, model))
        return false;
    ps_app_files_copy_files(files, model);
    return true;
}

static uint32_t job_meta_mask(const ps_ui_model *model, const char *path) {
    for (uint8_t i = 0; i < model->queue_count && i < PS_UI_QUEUE_MAX; i++) {
        if (strcmp(model->queue[i].name, path) == 0)
            return 1u << i;
    }
    for (uint8_t i = 0; i < model->history_count && i < PS_UI_HISTORY_MAX; i++) {
        if (strcmp(model->history[i].name, path) == 0)
            return 1u << (PS_UI_QUEUE_MAX + i);
    }
    return 0;
}

static bool start_history_queue_thumb(ps_app_files *files, const ps_ui_model *model, int64_t now) {
    if (!files->thumbnails || !ps_app_files_thumbs_supported() ||
        model->active_screen != PS_SCREEN_ID_print || now < files->next_meta_ms)
        return false;
    for (unsigned i = 0; i < PS_UI_QUEUE_MAX + PS_UI_HISTORY_MAX; i++) {
        uint32_t mask = 1u << i;
        if (files->job_meta_done & mask)
            continue;
        const char *path = NULL;
        if (i < model->queue_count && i < PS_UI_QUEUE_MAX)
            path = model->queue[i].name;
        if (i >= PS_UI_QUEUE_MAX && i - PS_UI_QUEUE_MAX < model->history_count)
            path = model->history[i - PS_UI_QUEUE_MAX].name;
        if (!path || !path[0])
            continue;
        char key[PS_THUMB_KEY_MAX];
        ps_thumb_view view;
        ps_ui_job_thumb_key(key, sizeof(key), files->url.host, files->url.port, path);
        if (ps_thumb_cache_get(ps_ui_thumb_cache(), key, &view))
            continue;
        bool cached = false;
        for (uint8_t j = 0; j < model->file_count && j < PS_UI_FILES_MAX; j++)
            if (strcmp(model->files[j].path, path) == 0 &&
                ps_thumb_cache_get(ps_ui_thumb_cache(), model->files[j].thumbnail, &view)) {
                cached = true;
                break;
            }
        if (cached)
            continue;
        if (ps_app_files_start_job_meta(files, path, now)) {
            files->job_meta_done |= mask;
            return true;
        }
        files->job_meta_done &= ~mask;
    }
    return false;
}

bool ps_app_files_step(ps_app_files *files, ps_ui_model *model, bool live, int64_t now) {
    if (!files->enabled)
        return false;
    sync_current(files, ps_app_files_current_name(model));
    bool changed = sync_thumbnails(files, model);
    changed = ps_app_files_copy_current(files, model) || changed;
    if (ps_http_async_active(&files->job)) {
        uint8_t completed = files->kind;
        if (!ps_http_async_step(&files->job, files->response))
            return changed;
        if (ps_http_async_error(&files->job) == PS_OK) {
            if (files->kind == PS_APP_FILES_LIST) {
                ps_app_files_list_done(files, now);
                if (!ps_app_files_same_files(files, model)) {
                    ps_app_files_copy_files(files, model);
                    changed = true;
                }
            } else if (files->kind == PS_APP_FILES_META) {
                if (ps_app_files_finish_meta(files, now)) {
                    ps_app_files_copy_files(files, model);
                    ps_app_files_copy_current(files, model);
                    changed = true;
                } else if (!files->meta_current && files->meta_index == UINT16_MAX) {
                    files->job_meta_done &= ~job_meta_mask(model, files->meta_path);
                }
            } else if (files->kind == PS_APP_FILES_THUMB) {
                if (ps_app_files_finish_thumb(files, now)) {
                    if (!files->meta_current && files->meta_index == UINT16_MAX)
                        model->job_thumb_revision++;
                    ps_app_files_copy_files(files, model);
                    ps_app_files_copy_current(files, model);
                    changed = true;
                } else if (!files->meta_current && files->meta_index == UINT16_MAX) {
                    files->job_meta_done &= ~job_meta_mask(model, files->meta_path);
                }
            } else if (files->kind == PS_APP_FILES_HISTORY) {
                if (ps_app_files_finish_history(files, now) &&
                    !ps_app_files_same_history(files, model)) {
                    files->job_meta_done = 0;
                    ps_app_files_copy_history(files, model);
                    changed = true;
                }
            } else if (files->kind == PS_APP_FILES_QUEUE) {
                if (ps_app_files_finish_queue(files, model, now)) {
                    files->job_meta_done = 0;
                    changed = true;
                }
            }
        } else if (files->kind == PS_APP_FILES_LIST) {
            files->list_refresh_pending = true;
            files->next_list_ms = now + PS_FILES_RETRY_MS;
        } else if (files->kind == PS_APP_FILES_META) {
            if (files->meta_current)
                files->next_current_ms = now + PS_FILES_CURRENT_RETRY_MS;
            else if (files->meta_index < ps_app_files_visible_count(files))
                files->meta_done &= (uint16_t)(~(1u << files->meta_index));
            if (!files->meta_current && files->meta_index == UINT16_MAX)
                files->job_meta_done &= ~job_meta_mask(model, files->meta_path);
            files->next_meta_ms = now + PS_FILES_RETRY_MS;
        } else if (files->kind == PS_APP_FILES_HISTORY) {
            files->next_history_ms = now + PS_FILES_HISTORY_RETRY_MS;
        } else if (files->kind == PS_APP_FILES_QUEUE) {
            files->next_queue_ms = now + PS_FILES_QUEUE_RETRY_MS;
        } else {
            ps_app_files_thumb_failed(files, now);
            if (!files->meta_current && files->meta_index < ps_app_files_visible_count(files))
                files->meta_done &= (uint16_t)(~(1u << files->meta_index));
            if (!files->meta_current && files->meta_index == UINT16_MAX)
                files->job_meta_done &= ~job_meta_mask(model, files->meta_path);
        }
        if (files->kind == completed)
            cancel_request(files);
        return changed;
    }
    if (now >= files->next_list_ms && (files->list_refresh_pending || !live || model->link_stale)) {
        ps_app_files_start_list(files, now);
        return changed;
    }
    if (!live)
        return changed;
    {
        bool history_allowed = model->caps.flags == 0 || (model->caps.flags & PS_CAP_HISTORY) != 0;
        if (history_allowed && now >= files->next_history_ms &&
            ps_app_files_start_history(files, now))
            return changed;
    }
    if (ps_app_files_start_current(files, now))
        return changed;
    if (ps_app_files_queue_allowed(model)) {
        if (now >= files->next_queue_ms && ps_app_files_start_queue(files, now))
            return changed;
    } else if (ps_app_files_drop_queue(files, model)) {
        return true;
    }
    bool jobs_visible =
        model->active_screen == PS_SCREEN_ID_print && ps_print_tab() == PS_PRINT_TAB_QUEUE;
    if (jobs_visible && !files->jobs_visible)
        files->job_meta_done = 0;
    files->jobs_visible = jobs_visible;
    if (jobs_visible && start_history_queue_thumb(files, model, now))
        return changed;
    ps_app_files_start_next_meta(files, now);
    return changed;
}

void ps_app_files_close(ps_app_files *files) {
    ps_http_async_abort(&files->job);
    ps_camera_fetch_set_printer(NULL, NULL);
}
