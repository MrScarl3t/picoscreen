/*
 * Purpose: Copies and compares fetched file, job queue and history UI models.
 * Ownership: Mutates caller-owned UI models and file fetch state.
 * Threading: Single runtime poll-loop owner.
 * Lifetime: UI models copy all values and strings; no retained model pointers.
 * Related: app/ps_app_files.c, app/ps_app_files_internal.h.
 */
#include "app/ps_app_files_internal.h"

#include <stdio.h>
#include <string.h>

uint16_t ps_app_files_visible_count(const ps_app_files *files) {
    uint16_t count = files->list.visible_count;
    return count > PS_UI_FILES_MAX ? PS_UI_FILES_MAX : count;
}

void ps_app_files_copy_files(ps_app_files *files, ps_ui_model *model) {
    uint16_t count = ps_app_files_visible_count(files);
    uint16_t index;
    memset(model->files, 0, sizeof(model->files));
    for (index = 0; index < count; index++) {
        const ps_file_entry *entry = ps_files_at(&files->list, index);
        ps_ui_file *target = &model->files[index];
        if (entry == NULL)
            break;
        snprintf(target->name, sizeof(target->name), "%s", entry->name);
        snprintf(target->path, sizeof(target->path), "%s", entry->path);
        snprintf(target->thumbnail, sizeof(target->thumbnail), "%s",
                 model->thumbnails ? entry->thumbnail : "");
        snprintf(target->filament_type, sizeof(target->filament_type), "%s", entry->filament_type);
        target->size = entry->size;
        target->modified = entry->modified;
        target->minutes = entry->estimated_s / 60u;
        target->grams = entry->filament_g;
    }
    model->file_count = (uint8_t)count;
}

const char *ps_app_files_current_name(const ps_ui_model *model) {
    return model->snap.state == PS_PRINT_STANDBY ? "" : model->snap.filename;
}

bool ps_app_files_copy_current(const ps_app_files *files, ps_ui_model *model) {
    bool valid =
        files->current_valid && strcmp(files->current_key, ps_app_files_current_name(model)) == 0;
    uint32_t estimated = valid ? files->current_estimated_s : 0;
    float grams = valid ? files->current_filament_g : 0.0f;
    const char *thumb = valid && model->thumbnails ? files->current_thumb : "";
    bool changed = model->current_meta_valid != valid || model->current_estimated_s != estimated ||
                   model->current_filament_g != grams || strcmp(model->current_thumbnail, thumb);
    model->current_estimated_s = estimated;
    model->current_filament_g = grams;
    model->current_meta_valid = valid;
    snprintf(model->current_thumbnail, sizeof(model->current_thumbnail), "%s", thumb);
    return changed;
}

static uint16_t visible_history_count(const ps_app_files *files) {
    uint16_t count = files->history.count;
    return count > PS_UI_HISTORY_MAX ? PS_UI_HISTORY_MAX : count;
}

void ps_app_files_copy_history(const ps_app_files *files, ps_ui_model *model) {
    uint16_t count = visible_history_count(files);
    memset(model->history, 0, sizeof(model->history));
    for (uint16_t index = 0; index < count; index++) {
        const ps_history_entry *entry = &files->history.entries[index];
        ps_ui_history_item *target = &model->history[index];
        snprintf(target->name, sizeof(target->name), "%s", entry->name);
        snprintf(target->status, sizeof(target->status), "%s", entry->status);
        target->minutes = entry->duration_s / 60u;
        target->grams = entry->filament_mm * PS_FILES_MM_TO_G;
    }
    model->history_count = (uint8_t)count;
}

bool ps_app_files_same_history(const ps_app_files *files, const ps_ui_model *model) {
    uint16_t count = visible_history_count(files);
    if (model->history_count != count)
        return false;
    for (uint16_t index = 0; index < count; index++) {
        const ps_history_entry *entry = &files->history.entries[index];
        const ps_ui_history_item *item = &model->history[index];
        if (strcmp(entry->name, item->name) != 0 || strcmp(entry->status, item->status) != 0 ||
            entry->duration_s / 60u != item->minutes ||
            entry->filament_mm * PS_FILES_MM_TO_G != item->grams) {
            return false;
        }
    }
    return true;
}

static uint16_t queue_visible(const ps_job_queue *queue) {
    return queue->count > PS_UI_QUEUE_MAX ? PS_UI_QUEUE_MAX : queue->count;
}

void ps_app_files_copy_queue(const ps_job_queue *queue, ps_ui_model *model) {
    uint16_t count = queue_visible(queue);
    memset(model->queue, 0, sizeof(model->queue));
    for (uint16_t index = 0; index < count; index++) {
        ps_ui_queue_item *target = &model->queue[index];
        snprintf(target->name, sizeof(target->name), "%s", queue->entries[index].name);
        target->minutes = queue->entries[index].estimated_s / 60u;
    }
    model->queue_count = (uint8_t)count;
}

bool ps_app_files_same_queue(const ps_job_queue *queue, const ps_ui_model *model) {
    uint16_t count = queue_visible(queue);
    if (model->queue_count != count)
        return false;
    for (uint16_t index = 0; index < count; index++) {
        const ps_queue_entry *entry = &queue->entries[index];
        const ps_ui_queue_item *item = &model->queue[index];
        if (strcmp(entry->name, item->name) != 0 || entry->estimated_s / 60u != item->minutes)
            return false;
    }
    return true;
}

bool ps_app_files_queue_allowed(const ps_ui_model *model) {
    if (model == NULL)
        return false;
    if (model->caps.flags != 0 && (model->caps.flags & PS_CAP_JOB_QUEUE) == 0)
        return false;
    if (model->modules != 0 && (model->modules & (1u << PS_MODULE_JOB_QUEUE)) == 0)
        return false;
    return true;
}

bool ps_app_files_drop_queue(ps_app_files *files, ps_ui_model *model) {
    bool changed = files->have_queue || model->queue_count != 0;
    ps_job_queue_clear(&files->queue);
    files->have_queue = false;
    if (changed) {
        memset(model->queue, 0, sizeof(model->queue));
        model->queue_count = 0;
    }
    return changed;
}

bool ps_app_files_same_files(const ps_app_files *files, const ps_ui_model *model) {
    uint16_t count = ps_app_files_visible_count(files);
    uint16_t index;
    if (model->file_count != count)
        return false;
    for (index = 0; index < count; index++) {
        const ps_file_entry *entry = ps_files_at(&files->list, index);
        const ps_ui_file *file = &model->files[index];
        if (entry == NULL || strcmp(entry->name, file->name) != 0 ||
            strcmp(entry->path, file->path) != 0 ||
            strcmp(model->thumbnails ? entry->thumbnail : "", file->thumbnail) != 0 ||
            strcmp(entry->filament_type, file->filament_type) != 0 || entry->size != file->size ||
            entry->modified != file->modified || entry->estimated_s / 60u != file->minutes ||
            entry->filament_g != file->grams) {
            return false;
        }
    }
    return true;
}

bool ps_app_files_reapply(ps_app_files *files, ps_ui_model *model) {
    bool changed = ps_app_files_copy_current(files, model);
    if (files->have_list && !ps_app_files_same_files(files, model)) {
        ps_app_files_copy_files(files, model);
        changed = true;
    }
    if (files->have_history && !ps_app_files_same_history(files, model)) {
        ps_app_files_copy_history(files, model);
        changed = true;
    }
    if (files->have_queue && !ps_app_files_same_queue(&files->queue, model)) {
        ps_app_files_copy_queue(&files->queue, model);
        changed = true;
    }
    return changed;
}
