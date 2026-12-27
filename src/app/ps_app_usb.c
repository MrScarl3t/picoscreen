/*
 * Purpose: Refreshes Moonraker's USB-root file list through the async HTTP job.
 * Ownership: Owns its job and parsed state; borrows app response storage until close.
 * Threading: Single-threaded; called from the runtime poll loop only.
 * Lifetime: One request at a time; close() aborts and frees the descriptor.
 * Related: app/ps_app_usb.h, net/ps_http_async.h, core/ps_files.h.
 */
#include "app/ps_app_usb.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "net/ps_files_net.h"

#define PS_USB_LIST_PATH "/server/files/list?root=usb"
#define PS_USB_REFRESH_MS 10000
#define PS_USB_RETRY_MS 5000

static bool usb_files_equal(const ps_ui_file *a, const ps_ui_file *b, uint16_t count) {
    return count == 0 || memcmp(a, b, count * sizeof(*a)) == 0;
}

static void copy_usb(ps_app_usb *usb, ps_ui_model *model) {
    if (usb->file_count > 0) {
        memcpy(model->usb_files, usb->files, usb->file_count * sizeof(usb->files[0]));
    }
    if (model->usb_file_count > usb->file_count) {
        memset(&model->usb_files[usb->file_count], 0,
               (size_t)(model->usb_file_count - usb->file_count) * sizeof(model->usb_files[0]));
    }
    model->usb_file_count = usb->file_count;
}

static void start_list(ps_app_usb *usb, int64_t now) {
    ps_http_timeouts timeouts;
    ps_http_timeouts_default(&timeouts);
    if (ps_http_async_begin(&usb->job, &usb->url, PS_USB_LIST_PATH, usb->token, &timeouts) !=
        PS_OK) {
        usb->next_list_ms = now + PS_USB_RETRY_MS;
    }
}

static bool list_done(ps_app_usb *usb, ps_ui_model *model, int64_t now) {
    static ps_file_list s_list;
    ps_ui_file *files = usb->files;
    uint16_t prev_count = usb->file_count;
    uint16_t count, index;
    bool changed;
    ps_files_init(&s_list);
    if (ps_parse_file_list(usb->response->body, usb->response->body_length, &s_list) != PS_OK) {
        usb->next_list_ms = now + PS_USB_RETRY_MS;
        return false;
    }
    ps_files_apply(&s_list, "", PS_FILE_SORT_NEWEST);
    count = s_list.visible_count > PS_UI_USB_FILES_MAX ? PS_UI_USB_FILES_MAX : s_list.visible_count;
    for (index = 0; index < count; index++) {
        const ps_file_entry *entry = ps_files_at(&s_list, index);
        ps_ui_file *target = &files[index];
        memset(target, 0, sizeof(*target));
        snprintf(target->name, sizeof(target->name), "%s", entry->name);
        snprintf(target->path, sizeof(target->path), "%s", entry->path);
        snprintf(target->thumbnail, sizeof(target->thumbnail), "%s", entry->thumbnail);
        snprintf(target->filament_type, sizeof(target->filament_type), "%s", entry->filament_type);
        target->size = entry->size;
        target->modified = entry->modified;
        target->minutes = entry->estimated_s / 60u;
        target->grams = entry->filament_g;
    }
    if (prev_count > count) {
        memset(&files[count], 0, (size_t)(prev_count - count) * sizeof(files[0]));
    }
    changed = model->usb_file_count != count || !usb_files_equal(model->usb_files, files, count);
    usb->file_count = (uint8_t)count;
    usb->have_list = true;
    usb->next_list_ms = now + PS_USB_REFRESH_MS;
    if (changed)
        copy_usb(usb, model);
    return changed;
}

void ps_app_usb_init(ps_app_usb *usb, const ps_app_options *options, bool allow,
                     ps_http_response *response) {
    const char *token = getenv("PICOSCREEN_MOONRAKER_TOKEN");
    if (usb == NULL || options == NULL || response == NULL) {
        return;
    }
    ps_http_async_reset(&usb->job);
    usb->response = response;
    usb->url.host[0] = '\0';
    usb->url.port = 0;
    usb->url.tls = false;
    usb->token[0] = '\0';
    memset(usb->files, 0, sizeof(usb->files));
    usb->file_count = 0;
    usb->next_list_ms = 0;
    usb->have_list = false;
    usb->enabled = false;
    if (!allow || options->url[0] == '\0' || ps_url_parse(options->url, &usb->url) != PS_OK ||
        !ps_url_supported_host(usb->url.host)) {
        return;
    }
    if (token != NULL) {
        snprintf(usb->token, sizeof(usb->token), "%s", token);
    }
    usb->enabled = true;
}

int ps_app_usb_fd(const ps_app_usb *usb) {
    return ps_http_async_active(&usb->job) ? usb->job.fd : -1;
}

short ps_app_usb_events(const ps_app_usb *usb) {
    return ps_http_async_events(&usb->job);
}

int64_t ps_app_usb_deadline(const ps_app_usb *usb) {
    return ps_http_async_deadline(&usb->job);
}

bool ps_app_usb_reapply(ps_app_usb *usb, ps_ui_model *model) {
    if (usb == NULL || model == NULL || !usb->enabled || !usb->have_list || !model->usb_present) {
        return false;
    }
    if (model->usb_file_count == usb->file_count &&
        usb_files_equal(model->usb_files, usb->files, usb->file_count)) {
        return false;
    }
    copy_usb(usb, model);
    return true;
}

bool ps_app_usb_step(ps_app_usb *usb, ps_ui_model *model, bool live, int64_t now) {
    bool changed = false;
    if (usb == NULL || model == NULL || !usb->enabled) {
        return false;
    }
    if (!model->usb_present) {
        if (ps_http_async_active(&usb->job)) {
            ps_http_async_abort(&usb->job);
        }
        usb->have_list = false;
        usb->next_list_ms = 0;
        if (model->usb_file_count != 0) {
            memset(model->usb_files, 0, sizeof(model->usb_files));
            model->usb_file_count = 0;
            changed = true;
        }
        return changed;
    }
    if (ps_http_async_active(&usb->job)) {
        if (!ps_http_async_step(&usb->job, usb->response)) {
            return false;
        }
        if (ps_http_async_error(&usb->job) == PS_OK) {
            changed = list_done(usb, model, now);
        } else {
            usb->next_list_ms = now + PS_USB_RETRY_MS;
        }
        ps_http_async_abort(&usb->job);
        return changed;
    }
    if (!live) {
        return false;
    }
    if (now >= usb->next_list_ms) {
        start_list(usb, now);
    }
    return false;
}

void ps_app_usb_close(ps_app_usb *usb) {
    if (usb != NULL) {
        ps_http_async_abort(&usb->job);
    }
}
