#include "ui/ps_ui_compare.h"
#include "ui/ps_ui.h"
#include <string.h>
extern ps_ui_model s_model;
bool ps_ui_usb_differ(const ps_ui_model *m) {
    for (uint16_t i = 0; i < m->usb_file_count && i < PS_UI_USB_FILES_MAX; i++) {
        const ps_ui_file *a = &m->usb_files[i], *b = &s_model.usb_files[i];
        if (a->size != b->size || a->modified != b->modified || a->minutes != b->minutes ||
            a->grams != b->grams || strcmp(a->name, b->name) || strcmp(a->path, b->path) ||
            strcmp(a->filament_type, b->filament_type) || strcmp(a->thumbnail, b->thumbnail))
            return true;
    }
    return m->usb_present != s_model.usb_present || m->usb_file_count != s_model.usb_file_count ||
           m->usb_refreshing != s_model.usb_refreshing ||
           strcmp(m->usb_mount, s_model.usb_mount) != 0;
}
bool ps_ui_files_differ(const ps_ui_model *m) {
    if (ps_ui_usb_differ(m) || m->job_thumb_revision != s_model.job_thumb_revision ||
        m->current_meta_valid != s_model.current_meta_valid ||
        m->current_estimated_s != s_model.current_estimated_s ||
        m->current_filament_g != s_model.current_filament_g ||
        strcmp(m->current_thumbnail, s_model.current_thumbnail) != 0 ||
        m->file_count != s_model.file_count || m->queue_count != s_model.queue_count ||
        m->history_count != s_model.history_count)
        return true;
    for (uint16_t i = 0; i < m->file_count && i < PS_UI_FILES_MAX; i++) {
        const ps_ui_file *a = &m->files[i], *b = &s_model.files[i];
        if (a->size != b->size || a->modified != b->modified || a->minutes != b->minutes ||
            a->grams != b->grams || strcmp(a->name, b->name) || strcmp(a->path, b->path) ||
            strcmp(a->thumbnail, b->thumbnail) || strcmp(a->filament_type, b->filament_type))
            return true;
    }
    for (uint16_t i = 0; i < m->queue_count && i < PS_UI_QUEUE_MAX; i++)
        if (m->queue[i].minutes != s_model.queue[i].minutes ||
            strcmp(m->queue[i].name, s_model.queue[i].name))
            return true;
    for (uint16_t i = 0; i < m->history_count && i < PS_UI_HISTORY_MAX; i++)
        if (m->history[i].minutes != s_model.history[i].minutes ||
            m->history[i].grams != s_model.history[i].grams ||
            strcmp(m->history[i].name, s_model.history[i].name) ||
            strcmp(m->history[i].status, s_model.history[i].status))
            return true;
    return false;
}
