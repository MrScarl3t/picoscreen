/*
 * Purpose: Implements bounded file, queue, and history tables with pure sorting.
 * Ownership: All storage lives inside caller-owned models; no pointers escape.
 * Threading: Single-owner mutation; read helpers are reentrant on immutable data.
 * Lifetime: Entries are copied values; index tables remain valid until mutation.
 * Related: core/ps_files.h, net/ps_files_net.c.
 */
#include "core/ps_files.h"
#include "core/ps_str.h"

#include <string.h>

static int compare_name(const ps_file_entry *left, const ps_file_entry *right) {
    size_t index = 0;
    while (left->name[index] != '\0' && right->name[index] != '\0') {
        char a = ps_lower_ascii(left->name[index]);
        char b = ps_lower_ascii(right->name[index]);
        if (a != b) {
            return a < b ? -1 : 1;
        }
        index++;
    }
    if (left->name[index] == right->name[index]) {
        return 0;
    }
    return left->name[index] == '\0' ? -1 : 1;
}

static int compare_entries(const ps_file_entry *left, const ps_file_entry *right,
                           ps_file_sort sort) {
    int result = 0;
    if (sort == PS_FILE_SORT_NEWEST) {
        result =
            left->modified == right->modified ? 0 : (left->modified > right->modified ? -1 : 1);
    } else if (sort == PS_FILE_SORT_OLDEST) {
        result =
            left->modified == right->modified ? 0 : (left->modified < right->modified ? -1 : 1);
    } else if (sort == PS_FILE_SORT_SIZE) {
        result = left->size == right->size ? 0 : (left->size > right->size ? -1 : 1);
    } else if (sort == PS_FILE_SORT_DURATION) {
        result = left->estimated_s == right->estimated_s
                     ? 0
                     : (left->estimated_s > right->estimated_s ? -1 : 1);
    }
    if (result == 0) {
        result = compare_name(left, right);
    }
    if (result == 0) {
        result = strcmp(left->path, right->path);
    }
    return result;
}

void ps_files_init(ps_file_list *list) {
    if (list == NULL) {
        return;
    }
    memset(list->entries, 0, sizeof(list->entries));
    list->count = 0;
    list->visible_count = 0;
    list->dirty = false;
    list->truncated = false;
}

void ps_files_clear(ps_file_list *list) {
    ps_files_init(list);
}

static const char *path_basename(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash != NULL ? slash + 1 : path;
}

ps_err_t ps_files_add(ps_file_list *list, const ps_file_entry *entry) {
    ps_file_entry copy;
    const char *name;
    if (list == NULL || entry == NULL || !ps_file_path_safe(entry->path)) {
        return PS_ERR_INVALID;
    }
    if (list->count >= PS_FILES_MAX) {
        return PS_ERR_NOMEM;
    }
    name = entry->name[0] != '\0' ? entry->name : path_basename(entry->path);
    if (name[0] == '\0') {
        return PS_ERR_INVALID;
    }
    memset(&copy, 0, sizeof(copy));
    if (!ps_copy_text(copy.path, sizeof(copy.path), entry->path) ||
        !ps_copy_text(copy.name, sizeof(copy.name), name) ||
        !ps_copy_text(copy.filament_type, sizeof(copy.filament_type), entry->filament_type) ||
        !ps_copy_text(copy.thumbnail, sizeof(copy.thumbnail), entry->thumbnail)) {
        return PS_ERR_INVALID;
    }
    copy.size = entry->size;
    copy.modified = entry->modified;
    copy.estimated_s = entry->estimated_s;
    copy.filament_mm = entry->filament_mm;
    copy.filament_g = entry->filament_g;
    list->entries[list->count++] = copy;
    return PS_OK;
}

static bool entry_matches(const ps_file_entry *entry, const char *query) {
    if (query == NULL || query[0] == '\0') {
        return true;
    }
    return ps_contains_ci(entry->name, query) || ps_contains_ci(entry->path, query);
}

void ps_files_apply(ps_file_list *list, const char *query, ps_file_sort sort) {
    if (list == NULL) {
        return;
    }
    list->visible_count = 0;
    for (uint16_t index = 0; index < list->count; index++) {
        if (entry_matches(&list->entries[index], query))
            list->visible[list->visible_count++] = index;
    }

    /* Merge indices instead of copying entries. The left run wins ties. */
    size_t count = list->visible_count;
    uint16_t *src = list->visible;
    uint16_t *dst = list->order;
    for (size_t width = 1; width < count; width *= 2) {
        for (size_t start = 0; start < count; start += 2 * width) {
            size_t middle = start + width < count ? start + width : count;
            size_t end = middle + width < count ? middle + width : count;
            size_t left = start;
            size_t right = middle;
            for (size_t out = start; out < end; out++) {
                if (right == end ||
                    (left < middle && compare_entries(&list->entries[src[left]],
                                                      &list->entries[src[right]], sort) <= 0))
                    dst[out] = src[left++];
                else
                    dst[out] = src[right++];
            }
        }
        uint16_t *swap = src;
        src = dst;
        dst = swap;
    }
    if (src != list->visible)
        memcpy(list->visible, src, count * sizeof(*src));
}

const ps_file_entry *ps_files_at(const ps_file_list *list, uint16_t position) {
    if (list == NULL || position >= list->visible_count) {
        return NULL;
    }
    return &list->entries[list->visible[position]];
}

static void job_queue_reset(ps_job_queue *queue) {
    memset(queue->entries, 0, sizeof(queue->entries));
    queue->count = 0;
    queue->dirty = false;
    queue->available = false;
    queue->truncated = false;
}

void ps_job_queue_init(ps_job_queue *queue) {
    if (queue == NULL) {
        return;
    }
    job_queue_reset(queue);
}

void ps_job_queue_clear(ps_job_queue *queue) {
    if (queue == NULL) {
        return;
    }
    job_queue_reset(queue);
}

ps_err_t ps_job_queue_add(ps_job_queue *queue, const ps_queue_entry *entry) {
    ps_queue_entry copy;
    if (queue == NULL || entry == NULL || entry->name[0] == '\0' || queue->count >= PS_QUEUE_MAX) {
        return queue != NULL && queue->count >= PS_QUEUE_MAX ? PS_ERR_NOMEM : PS_ERR_INVALID;
    }
    memset(&copy, 0, sizeof(copy));
    if (!ps_copy_text(copy.name, sizeof(copy.name), entry->name)) {
        return PS_ERR_INVALID;
    }
    copy.estimated_s = entry->estimated_s;
    copy.filament_mm = entry->filament_mm;
    copy.added = entry->added;
    queue->entries[queue->count++] = copy;
    return PS_OK;
}

static void history_reset(ps_history *history) {
    memset(history->entries, 0, sizeof(history->entries));
    history->count = 0;
    history->dirty = false;
    history->available = false;
    history->truncated = false;
}

void ps_history_init(ps_history *history) {
    if (history == NULL) {
        return;
    }
    history_reset(history);
}

void ps_history_clear(ps_history *history) {
    if (history == NULL) {
        return;
    }
    history_reset(history);
}

ps_err_t ps_history_add(ps_history *history, const ps_history_entry *entry) {
    ps_history_entry copy;
    if (history == NULL || entry == NULL || entry->name[0] == '\0') {
        return PS_ERR_INVALID;
    }
    if (history->count >= PS_HISTORY_MAX) {
        return PS_ERR_NOMEM;
    }
    memset(&copy, 0, sizeof(copy));
    if (!ps_copy_text(copy.name, sizeof(copy.name), entry->name) ||
        !ps_copy_text(copy.status, sizeof(copy.status), entry->status)) {
        return PS_ERR_INVALID;
    }
    copy.duration_s = entry->duration_s;
    copy.filament_mm = entry->filament_mm;
    copy.ended = entry->ended;
    history->entries[history->count++] = copy;
    return PS_OK;
}

bool ps_file_path_safe(const char *path) {
    size_t index = 0;
    if (path == NULL || path[0] == '\0' || path[0] == '/' || strlen(path) >= PS_FILE_PATH_MAX) {
        return false;
    }
    while (path[index] != '\0') {
        unsigned char character = (unsigned char)path[index];
        if (character < 0x20u || character == '\\' || character == ':' || character == '*') {
            return false;
        }
        if (character == '.' && path[index + 1] == '.' && (index == 0 || path[index - 1] == '/') &&
            (path[index + 2] == '\0' || path[index + 2] == '/')) {
            return false;
        }
        index++;
    }
    return true;
}

const char *ps_file_sort_name(ps_file_sort sort) {
    switch (sort) {
    case PS_FILE_SORT_NAME:
        return "Name";
    case PS_FILE_SORT_OLDEST:
        return "Oldest";
    case PS_FILE_SORT_SIZE:
        return "Size";
    case PS_FILE_SORT_DURATION:
        return "Time";
    case PS_FILE_SORT_NEWEST:
    default:
        return "Newest";
    }
}
