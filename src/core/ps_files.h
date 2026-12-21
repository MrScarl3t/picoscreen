/*
 * Purpose: Defines bounded G-code file, job queue, and print history models.
 * Ownership: Callers own every model; entries use inline strings only.
 * Threading: Plain values; one owner mutates a model at a time.
 * Lifetime: No heap; filter/sort operate on index tables inside the model.
 * Related: net/ps_files_net.h, ui/ps_ui_types.h.
 */
#ifndef PS_FILES_H
#define PS_FILES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ps_budget.h"
#include "core/ps_err.h"
#include "core/ps_types.h"

#define PS_FILE_PATH_MAX 192
#define PS_FILE_THUMB_MAX 160
#define PS_FILE_FILAMENT_MAX 24
#define PS_FILE_STATUS_MAX 24
#define PS_QUEUE_MAX 16
#define PS_HISTORY_MAX 32

#if PS_TIER_ID <= 1
#define PS_FILES_MAX 16
#elif PS_TIER_ID == 2
#define PS_FILES_MAX 64
#elif PS_TIER_ID == 3
#define PS_FILES_MAX 96
#else
#define PS_FILES_MAX 128
#endif

typedef enum ps_file_sort {
    PS_FILE_SORT_NEWEST = 0,
    PS_FILE_SORT_NAME = 1,
    PS_FILE_SORT_SIZE = 2,
    PS_FILE_SORT_DURATION = 3,
    PS_FILE_SORT_OLDEST = 4
} ps_file_sort;

typedef struct ps_file_entry {
    char path[PS_FILE_PATH_MAX];
    char name[PS_FILENAME_MAX];
    uint64_t size;
    int64_t modified;
    uint32_t estimated_s;
    float filament_mm;
    float filament_g;
    char filament_type[PS_FILE_FILAMENT_MAX];
    char thumbnail[PS_FILE_THUMB_MAX];
} ps_file_entry;

typedef struct ps_file_list {
    ps_file_entry entries[PS_FILES_MAX];
    uint16_t order[PS_FILES_MAX];
    uint16_t visible[PS_FILES_MAX];
    uint16_t count;
    uint16_t visible_count;
    bool dirty;
    bool truncated;
} ps_file_list;

typedef struct ps_queue_entry {
    char name[PS_FILENAME_MAX];
    uint32_t estimated_s;
    float filament_mm;
    int64_t added;
} ps_queue_entry;

typedef struct ps_job_queue {
    ps_queue_entry entries[PS_QUEUE_MAX];
    uint16_t count;
    bool dirty;
    bool available;
    bool truncated;
} ps_job_queue;

typedef struct ps_history_entry {
    char name[PS_FILENAME_MAX];
    char status[PS_FILE_STATUS_MAX];
    uint32_t duration_s;
    float filament_mm;
    int64_t ended;
} ps_history_entry;

typedef struct ps_history {
    ps_history_entry entries[PS_HISTORY_MAX];
    uint16_t count;
    bool dirty;
    bool available;
    bool truncated;
} ps_history;

void ps_files_init(ps_file_list *list);
void ps_files_clear(ps_file_list *list);
ps_err_t ps_files_add(ps_file_list *list, const ps_file_entry *entry);
void ps_files_apply(ps_file_list *list, const char *query, ps_file_sort sort);
const ps_file_entry *ps_files_at(const ps_file_list *list, uint16_t position);

void ps_job_queue_init(ps_job_queue *queue);
void ps_job_queue_clear(ps_job_queue *queue);
ps_err_t ps_job_queue_add(ps_job_queue *queue, const ps_queue_entry *entry);

void ps_history_init(ps_history *history);
void ps_history_clear(ps_history *history);
ps_err_t ps_history_add(ps_history *history, const ps_history_entry *entry);

bool ps_file_path_safe(const char *path);
const char *ps_file_sort_name(ps_file_sort sort);

#endif /* PS_FILES_H */
