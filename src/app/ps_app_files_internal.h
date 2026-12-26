/*
 * Purpose: Shares internal file refresh, metadata and UI model contracts.
 * Ownership: Mutates the caller's file fetch state and UI models only.
 * Threading: Single poll-loop owner; no concurrent jobs.
 * Lifetime: Request buffers are owned by the fetch state; models copy strings.
 * Related: app/ps_app_files.c, app/ps_app_files_request.c.
 */
#ifndef PS_APP_FILES_INTERNAL_H
#define PS_APP_FILES_INTERNAL_H

#include "app/ps_app_files.h"
#include "core/ps_thumb_cache.h"

static inline bool ps_app_files_thumbs_supported(void) {
    return PS_THUMB_SLOTS > 0;
}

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

uint16_t ps_app_files_visible_count(const ps_app_files *files);
void ps_app_files_copy_files(ps_app_files *files, ps_ui_model *model);
const char *ps_app_files_current_name(const ps_ui_model *model);
bool ps_app_files_copy_current(const ps_app_files *files, ps_ui_model *model);
void ps_app_files_copy_history(const ps_app_files *files, ps_ui_model *model);
bool ps_app_files_same_history(const ps_app_files *files, const ps_ui_model *model);
void ps_app_files_copy_queue(const ps_job_queue *queue, ps_ui_model *model);
bool ps_app_files_same_queue(const ps_job_queue *queue, const ps_ui_model *model);
bool ps_app_files_queue_allowed(const ps_ui_model *model);
bool ps_app_files_drop_queue(ps_app_files *files, ps_ui_model *model);
bool ps_app_files_same_files(const ps_app_files *files, const ps_ui_model *model);
void ps_app_files_start_list(ps_app_files *files, int64_t now);
bool ps_app_files_start_history(ps_app_files *files, int64_t now);
bool ps_app_files_start_queue(ps_app_files *files, int64_t now);
bool ps_app_files_start_current(ps_app_files *files, int64_t now);
bool ps_app_files_start_next_meta(ps_app_files *files, int64_t now);
bool ps_app_files_start_job_meta(ps_app_files *files, const char *path, int64_t now);
void ps_app_files_list_done(ps_app_files *files, int64_t now);
void ps_app_files_mark_meta_done(ps_app_files *files);
bool ps_app_files_finish_meta(ps_app_files *files, int64_t now);
bool ps_app_files_finish_history(ps_app_files *files, int64_t now);
bool ps_app_files_finish_queue(ps_app_files *files, ps_ui_model *model, int64_t now);
void ps_app_files_thumb_failed(ps_app_files *files, int64_t now);
bool ps_app_files_finish_thumb(ps_app_files *files, int64_t now);

#endif /* PS_APP_FILES_INTERNAL_H */
