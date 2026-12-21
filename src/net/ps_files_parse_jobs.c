/*
 * Purpose: Parses bounded Moonraker job queue and print history responses.
 * Ownership: Caller provides mutable JSON and destination models.
 * Threading: Pure per-call parsing with a temporary heap arena; no shared state.
 * Lifetime: Destination models copy strings; JSON is released before return.
 * Related: net/ps_files_parse.c, net/ps_files_parse_internal.h.
 */
#include "net/ps_files_net.h"
#include "net/ps_files_parse_internal.h"

ps_err_t ps_parse_job_queue(char *json, size_t length, ps_job_queue *queue) {
    ps_json_doc document;
    yyjson_val *result;
    yyjson_val *jobs;
    size_t index;
    ps_err_t error;
    if (queue == NULL) {
        return PS_ERR_INVALID;
    }
    ps_job_queue_clear(queue);
    queue->available = true;
    queue->truncated = false;
    error = ps_json_parse_temporary(json, length, &document);
    if (error != PS_OK) {
        queue->available = false;
        return error;
    }
    result = result_value(&document);
    jobs = yyjson_is_obj(result) ? yyjson_obj_get(result, "queued_jobs") : NULL;
    if (!yyjson_is_arr(jobs)) {
        ps_json_release(&document);
        queue->available = false;
        return PS_ERR_PROTOCOL;
    }
    for (index = 0; index < yyjson_arr_size(jobs); index++) {
        yyjson_val *item = yyjson_arr_get(jobs, index);
        ps_queue_entry entry;
        const char *name;
        if (!yyjson_is_obj(item)) {
            continue;
        }
        name = text_value(item, "filename");
        if (name == NULL || name[0] == '\0') {
            continue;
        }
        memset(&entry, 0, sizeof(entry));
        ps_copy_text(entry.name, sizeof(entry.name), base_name(name));
        entry.estimated_s = number_u32(item, "estimated_time", 0);
        entry.filament_mm = (float)finite_number(item, "filament_total", 0.0);
        entry.added = number_i64(item, "time_added", 0);
        if (ps_job_queue_add(queue, &entry) != PS_OK) {
            queue->truncated = true;
            break;
        }
    }
    ps_json_release(&document);
    return PS_OK;
}

ps_err_t ps_parse_history(char *json, size_t length, ps_history *history) {
    ps_json_doc document;
    yyjson_val *result;
    yyjson_val *jobs;
    size_t index;
    ps_err_t error;
    if (history == NULL) {
        return PS_ERR_INVALID;
    }
    ps_history_clear(history);
    history->available = true;
    history->truncated = false;
    error = ps_json_parse_temporary(json, length, &document);
    if (error != PS_OK) {
        history->available = false;
        return error;
    }
    result = result_value(&document);
    jobs = yyjson_is_obj(result) ? yyjson_obj_get(result, "jobs") : NULL;
    if (!yyjson_is_arr(jobs)) {
        ps_json_release(&document);
        history->available = false;
        return PS_ERR_PROTOCOL;
    }
    for (index = 0; index < yyjson_arr_size(jobs); index++) {
        yyjson_val *item = yyjson_arr_get(jobs, index);
        ps_history_entry entry;
        const char *name;
        if (!yyjson_is_obj(item)) {
            continue;
        }
        name = text_value(item, "filename");
        if (name == NULL || name[0] == '\0') {
            continue;
        }
        memset(&entry, 0, sizeof(entry));
        if (strlen(name) >= sizeof(entry.name)) {
            history->truncated = true;
            continue;
        }
        ps_copy_text(entry.name, sizeof(entry.name), name);
        ps_copy_text(entry.status, sizeof(entry.status), text_value(item, "status"));
        entry.duration_s = number_u32(item, "print_duration", 0);
        entry.filament_mm = (float)finite_number(item, "filament_used", 0.0);
        entry.ended = number_i64(item, "end_time", 0);
        if (ps_history_add(history, &entry) != PS_OK) {
            history->truncated = true;
            break;
        }
    }
    ps_json_release(&document);
    return PS_OK;
}
