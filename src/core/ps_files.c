/*
 * Purpose: Implements bounded file, queue, and history tables with pure sorting.
 * Ownership: All storage lives inside caller-owned models; no pointers escape.
 * Threading: Single-owner mutation; read helpers are reentrant on immutable data.
 * Lifetime: Entries are copied values; index tables remain valid until mutation.
 * Related: core/ps_files.h, net/ps_files_net.c.
 */
#include "core/ps_files.h"

#include <string.h>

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

static char lower_char(char character) {
    if (character >= 'A' && character <= 'Z') {
        return (char)(character - 'A' + 'a');
    }
    return character;
}

static bool contains_ci(const char *text, const char *needle) {
    size_t text_length;
    size_t needle_length;
    size_t index;
    if (needle == NULL || needle[0] == '\0') {
        return true;
    }
    text_length = strlen(text);
    needle_length = strlen(needle);
    if (needle_length > text_length) {
        return false;
    }
    for (index = 0; index + needle_length <= text_length; index++) {
        size_t offset;
        for (offset = 0; offset < needle_length; offset++) {
            if (lower_char(text[index + offset]) != lower_char(needle[offset])) {
                break;
            }
        }
        if (offset == needle_length) {
            return true;
        }
    }
    return false;
}

static int compare_name(const ps_file_entry *left, const ps_file_entry *right) {
    size_t index = 0;
    while (left->name[index] != '\0' && right->name[index] != '\0') {
        char a = lower_char(left->name[index]);
        char b = lower_char(right->name[index]);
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

ps_err_t ps_files_add(ps_file_list *list, const ps_file_entry *entry) {
    ps_file_entry *target;
    if (list == NULL || entry == NULL || !ps_file_path_safe(entry->path)) {
        return PS_ERR_INVALID;
    }
    if (list->count >= PS_FILES_MAX) {
        return PS_ERR_NOMEM;
    }
    target = &list->entries[list->count++];
    memset(target, 0, sizeof(*target));
    copy_text(target->path, sizeof(target->path), entry->path);
    copy_text(target->name, sizeof(target->name),
              entry->name[0] != '\0' ? entry->name : entry->path);
    target->size = entry->size;
    target->modified = entry->modified;
    target->estimated_s = entry->estimated_s;
    target->filament_mm = entry->filament_mm;
    target->filament_g = entry->filament_g;
    copy_text(target->filament_type, sizeof(target->filament_type), entry->filament_type);
    copy_text(target->thumbnail, sizeof(target->thumbnail), entry->thumbnail);
    return PS_OK;
}

static bool entry_matches(const ps_file_entry *entry, const char *query) {
    if (query == NULL || query[0] == '\0') {
        return true;
    }
    return contains_ci(entry->name, query) || contains_ci(entry->path, query);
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
    ps_queue_entry *target;
    if (queue == NULL || entry == NULL || entry->name[0] == '\0' || queue->count >= PS_QUEUE_MAX) {
        return queue != NULL && queue->count >= PS_QUEUE_MAX ? PS_ERR_NOMEM : PS_ERR_INVALID;
    }
    target = &queue->entries[queue->count++];
    memset(target, 0, sizeof(*target));
    copy_text(target->name, sizeof(target->name), entry->name);
    target->estimated_s = entry->estimated_s;
    target->filament_mm = entry->filament_mm;
    target->added = entry->added;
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
    ps_history_entry *target;
    if (history == NULL || entry == NULL || entry->name[0] == '\0') {
        return PS_ERR_INVALID;
    }
    if (history->count >= PS_HISTORY_MAX) {
        return PS_ERR_NOMEM;
    }
    target = &history->entries[history->count++];
    memset(target, 0, sizeof(*target));
    copy_text(target->name, sizeof(target->name), entry->name);
    copy_text(target->status, sizeof(target->status), entry->status);
    target->duration_s = entry->duration_s;
    target->filament_mm = entry->filament_mm;
    target->ended = entry->ended;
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
    case PS_FILE_SORT_SIZE:
        return "Size";
    case PS_FILE_SORT_DURATION:
        return "Time";
    case PS_FILE_SORT_NEWEST:
    default:
        return "Newest";
    }
}
