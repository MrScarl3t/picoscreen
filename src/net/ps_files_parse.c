/*
 * Purpose: Parses bounded Moonraker file list and metadata JSON.
 * Ownership: Caller provides mutable JSON and destination models.
 * Threading: Pure per-call parsing with a stack arena; no shared state.
 * Lifetime: Destination models copy all strings; JSON is released before return.
 * Related: net/ps_files_net.c, core/ps_files.c, net/ps_json.h.
 */
#include "net/ps_files_net.h"
#include "net/ps_files_parse_internal.h"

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
    error = ps_json_parse(json, length, arena, sizeof(arena), &document);
    if (error != PS_OK) {
        return error;
    }
    result = result_value(&document);
    if (!yyjson_is_arr(result)) {
        ps_json_release(&document);
        return PS_ERR_PROTOCOL;
    }
    ps_files_clear(list);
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
    entry->filament_mm = (float)fmax(0.0, finite_number(result, "filament_total", 0.0));
    entry->filament_g = (float)fmax(0.0, finite_number(result, "filament_weight_total", 0.0));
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
