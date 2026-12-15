/*
 * Purpose: Parses bounded Moonraker file, metadata, queue, and history JSON.
 * Ownership: Caller provides mutable JSON and destination models.
 * Threading: Pure per-call parsing with a stack arena; no shared state.
 * Lifetime: Destination models copy all strings; JSON is released before return.
 * Related: net/ps_files_net.c, core/ps_files.c, net/ps_json.h.
 */
#include "net/ps_files_net.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "net/ps_json.h"

static yyjson_val *result_value(ps_json_doc *document) {
    if (!yyjson_is_obj(document->root)) {
        return NULL;
    }
    if (yyjson_obj_get(document->root, "error") != NULL) {
        return NULL;
    }
    return yyjson_obj_get(document->root, "result");
}

static void copy_text(char *out, size_t capacity, const char *text) {
    size_t length;
    if (out == NULL || capacity == 0) {
        return;
    }
    out[0] = '\0';
    if (text == NULL) {
        return;
    }
    length = strlen(text);
    if (length >= capacity) {
        length = capacity - 1;
    }
    memcpy(out, text, length);
    out[length] = '\0';
}

static const char *text_value(yyjson_val *object, const char *key) {
    yyjson_val *value = yyjson_obj_get(object, key);
    return yyjson_is_str(value) ? yyjson_get_str(value) : NULL;
}

static double finite_number(yyjson_val *object, const char *key, double fallback) {
    yyjson_val *value = yyjson_obj_get(object, key);
    double number;
    if (!yyjson_is_num(value)) {
        return fallback;
    }
    number = yyjson_get_num(value);
    return isfinite(number) ? number : fallback;
}

static uint64_t number_u64(yyjson_val *object, const char *key, uint64_t fallback) {
    double number = finite_number(object, key, (double)fallback);
    if (number < 0.0) {
        return fallback;
    }
    if (number > 9.0e18) {
        return 9000000000000000000ull;
    }
    return (uint64_t)number;
}

static int64_t number_i64(yyjson_val *object, const char *key, int64_t fallback) {
    double number = finite_number(object, key, (double)fallback);
    if (number > 9.0e18) {
        return 9000000000000000000ll;
    }
    if (number < -9.0e18) {
        return -9000000000000000000ll;
    }
    return (int64_t)number;
}

static uint32_t number_u32(yyjson_val *object, const char *key, uint32_t fallback) {
    double number = finite_number(object, key, (double)fallback);
    if (number < 0.0) {
        return fallback;
    }
    if (number > 4294967295.0) {
        return UINT32_MAX;
    }
    return (uint32_t)number;
}

static const char *base_name(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash == NULL ? path : slash + 1;
}

#define PS_THUMB_MAX_DIM 512

typedef struct thumb_pick {
    const char *path;
    int64_t width;
    int64_t height;
} thumb_pick;

static bool thumb_better(const thumb_pick *current, int64_t width, int64_t height, bool largest) {
    if (current->path == NULL)
        return true;
    if (largest)
        return width > current->width || (width == current->width && height > current->height);
    return width < current->width || (width == current->width && height < current->height);
}

static void pick_thumbnail(yyjson_val *metadata, ps_file_entry *entry) {
    yyjson_val *thumbnails = yyjson_obj_get(metadata, "thumbnails");
    thumb_pick best = {0};
    thumb_pick fallback = {0};
    const char *unknown = NULL;
    size_t index;
    if (!yyjson_is_arr(thumbnails)) {
        return;
    }
    for (index = 0; index < yyjson_arr_size(thumbnails); index++) {
        yyjson_val *thumb = yyjson_arr_get(thumbnails, index);
        const char *path;
        int64_t width;
        int64_t height;
        int64_t size;
        if (!yyjson_is_obj(thumb)) {
            continue;
        }
        path = text_value(thumb, "relative_path");
        if (path == NULL || strlen(path) >= PS_FILE_THUMB_MAX || !ps_file_path_safe(path)) {
            continue;
        }
        size = number_i64(thumb, "size", -1);
        if (size > (int64_t)PS_FILES_THUMB_BYTES) {
            continue;
        }
        width = number_i64(thumb, "width", 0);
        height = number_i64(thumb, "height", 0);
        if (width <= 0 || height <= 0) {
            if (unknown == NULL)
                unknown = path;
        } else if (width <= PS_THUMB_MAX_DIM && height <= PS_THUMB_MAX_DIM) {
            if (thumb_better(&best, width, height, true)) {
                best.path = path;
                best.width = width;
                best.height = height;
            }
        } else if (thumb_better(&fallback, width, height, false)) {
            fallback.path = path;
            fallback.width = width;
            fallback.height = height;
        }
    }
    if (best.path != NULL)
        copy_text(entry->thumbnail, sizeof(entry->thumbnail), best.path);
    else if (fallback.path != NULL)
        copy_text(entry->thumbnail, sizeof(entry->thumbnail), fallback.path);
    else if (unknown != NULL)
        copy_text(entry->thumbnail, sizeof(entry->thumbnail), unknown);
}

ps_err_t ps_parse_file_list(char *json, size_t length, ps_file_list *list) {
    uint8_t arena[PS_JSON_ARENA_BYTES];
    ps_json_doc document;
    yyjson_val *result;
    size_t index;
    ps_err_t error;
    if (list == NULL) {
        return PS_ERR_INVALID;
    }
    ps_files_clear(list);
    error = ps_json_parse(json, length, arena, sizeof(arena), &document);
    if (error != PS_OK) {
        return error;
    }
    result = result_value(&document);
    if (!yyjson_is_arr(result)) {
        ps_json_release(&document);
        return PS_ERR_PROTOCOL;
    }
    for (index = 0; index < yyjson_arr_size(result); index++) {
        yyjson_val *item = yyjson_arr_get(result, index);
        ps_file_entry entry;
        const char *path;
        if (!yyjson_is_obj(item)) {
            continue;
        }
        path = text_value(item, "path");
        if (path == NULL || !ps_file_path_safe(path)) {
            continue;
        }
        memset(&entry, 0, sizeof(entry));
        copy_text(entry.path, sizeof(entry.path), path);
        copy_text(entry.name, sizeof(entry.name), base_name(path));
        entry.size = number_u64(item, "size", 0);
        entry.modified = number_i64(item, "modified", 0);
        if (ps_files_add(list, &entry) != PS_OK) {
            list->truncated = true;
            break;
        }
    }
    ps_json_release(&document);
    return PS_OK;
}

ps_err_t ps_parse_file_metadata(char *json, size_t length, ps_file_entry *entry) {
    uint8_t arena[PS_JSON_ARENA_BYTES];
    ps_json_doc document;
    yyjson_val *result;
    ps_err_t error;
    if (entry == NULL) {
        return PS_ERR_INVALID;
    }
    error = ps_json_parse(json, length, arena, sizeof(arena), &document);
    if (error != PS_OK) {
        return error;
    }
    result = result_value(&document);
    if (!yyjson_is_obj(result)) {
        ps_json_release(&document);
        return PS_ERR_PROTOCOL;
    }
    entry->estimated_s = number_u32(result, "estimated_time", 0);
    entry->filament_mm = (float)finite_number(result, "filament_total", 0.0);
    entry->filament_g = (float)finite_number(result, "filament_weight_total", 0.0);
    entry->size = number_u64(result, "size", entry->size);
    entry->modified = number_i64(result, "modified", entry->modified);
    if (entry->name[0] == '\0') {
        copy_text(entry->name, sizeof(entry->name), base_name(entry->path));
    }
    {
        yyjson_val *types = yyjson_obj_get(result, "filament_type");
        const char *type = yyjson_is_str(types) ? yyjson_get_str(types) : NULL;
        if (type == NULL && yyjson_is_arr(types) && yyjson_arr_size(types) > 0 &&
            yyjson_is_str(yyjson_arr_get(types, 0))) {
            type = yyjson_get_str(yyjson_arr_get(types, 0));
        }
        copy_text(entry->filament_type, sizeof(entry->filament_type), type);
    }
    pick_thumbnail(result, entry);
    ps_json_release(&document);
    return PS_OK;
}

ps_err_t ps_parse_job_queue(char *json, size_t length, ps_job_queue *queue) {
    uint8_t arena[PS_JSON_ARENA_BYTES];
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
    error = ps_json_parse(json, length, arena, sizeof(arena), &document);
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
        copy_text(entry.name, sizeof(entry.name), base_name(name));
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
    uint8_t arena[PS_JSON_ARENA_BYTES];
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
    error = ps_json_parse(json, length, arena, sizeof(arena), &document);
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
        copy_text(entry.name, sizeof(entry.name), base_name(name));
        copy_text(entry.status, sizeof(entry.status), text_value(item, "status"));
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
