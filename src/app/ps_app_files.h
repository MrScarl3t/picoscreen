/*
 * Purpose: Drives file-list, metadata, thumbnail, history, and queue fetches.
 * Ownership: Owns its job and parsed state; borrows app response storage until close.
 * Threading: Single-threaded; all calls happen on the runtime thread.
 * Lifetime: Fixed-size fields; close() aborts any in-flight socket.
 * Related: net/ps_http_async.h, net/ps_files_net.h, ui/ps_ui_util.c.
 */
#ifndef PS_APP_FILES_H
#define PS_APP_FILES_H

#include <stdbool.h>
#include <stdint.h>

#include "app/ps_app.h"
#include "core/ps_files.h"
#include "net/ps_http.h"
#include "net/ps_http_async.h"
#include "net/ps_url.h"
#include "ui/ps_ui_types.h"

typedef enum ps_app_files_kind {
    PS_APP_FILES_IDLE = 0,
    PS_APP_FILES_LIST,
    PS_APP_FILES_META,
    PS_APP_FILES_THUMB,
    PS_APP_FILES_HISTORY,
    PS_APP_FILES_QUEUE
} ps_app_files_kind;

typedef struct ps_app_files {
    ps_http_async job;
    ps_http_response *response;
    ps_url url;
    char token[PS_HTTP_MAX_TOKEN];
    ps_file_list list;
    ps_history history;
    ps_job_queue queue;

    /* Metadata completion memo, indexed like model->files. */
    uint16_t meta_done;
    uint32_t job_meta_done;
    bool jobs_visible;

    char meta_path[PS_FILE_PATH_MAX];
    char thumb_key[PS_FILE_THUMB_MAX];
    uint16_t meta_index;
    bool meta_current;

    char current_key[PS_FILENAME_MAX];
    char current_thumb[PS_FILE_THUMB_MAX];
    char current_relative[PS_FILE_THUMB_MAX];
    uint32_t current_estimated_s;
    float current_filament_g;
    bool current_valid;

    int64_t next_list_ms;
    int64_t next_meta_ms;
    int64_t next_current_ms;
    int64_t next_history_ms;
    int64_t next_queue_ms;
    uint8_t kind;
    bool list_refresh_pending;
    bool have_list;
    bool have_history;
    bool have_queue;
    bool enabled;
    bool thumbnails;
} ps_app_files;

/* Parses the Moonraker URL; `allow` false disables all fetching (bench). */
void ps_app_files_init(ps_app_files *files, const ps_app_options *options, bool allow,
                       ps_http_response *response);
/* Non-blocking fd to poll, or -1 when idle. */
int ps_app_files_fd(const ps_app_files *files);
short ps_app_files_events(const ps_app_files *files);
int64_t ps_app_files_deadline(const ps_app_files *files);
/* Copies fetched list, queue, history, and current-job metadata into the model. */
bool ps_app_files_reapply(ps_app_files *files, ps_ui_model *model);
/* Pulls matching refresh deadlines forward from session dirty flags. */
void ps_app_files_note_dirty(ps_app_files *files, uint32_t dirty);
/* Advances the job; true when the model or thumbnail cache changed. */
bool ps_app_files_step(ps_app_files *files, ps_ui_model *model, bool live, int64_t now);
void ps_app_files_close(ps_app_files *files);

#endif /* PS_APP_FILES_H */
