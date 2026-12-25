#include "ps_ui_test_harness.h"

ps_err_t sink_capture_file_intent(const ps_command_intent *intent, void *user_data) {
    file_intent_capture *cap = user_data;
    if (!cap || !intent)
        return PS_OK;
    cap->calls++;
    cap->kind = intent->kind;
    cap->confirmed = intent->confirmed;
    cap->bed_mesh = false;
    cap->level = false;
    cap->purge = false;
    cap->text[0] = '\0';
    cap->dest[0] = '\0';
    if (intent->kind == PS_INTENT_PRINT_START || intent->kind == PS_INTENT_QUEUE_ADD) {
        snprintf(cap->text, sizeof(cap->text), "%s", intent->data.print_start.filename);
        cap->bed_mesh = intent->data.print_start.bed_mesh;
        cap->level = intent->data.print_start.level;
        cap->purge = intent->data.print_start.purge;
    } else if (intent->kind == PS_INTENT_FILE_DELETE) {
        snprintf(cap->text, sizeof(cap->text), "%s", intent->data.file_delete.path);
    } else if (intent->kind == PS_INTENT_FILE_COPY) {
        snprintf(cap->text, sizeof(cap->text), "%s", intent->data.file_copy.source);
        snprintf(cap->dest, sizeof(cap->dest), "%s", intent->data.file_copy.dest);
    }
    return PS_OK;
}

ps_err_t sink_capture_gcode(const ps_command_intent *intent, void *user_data) {
    gcode_capture *capture = user_data;
    if (!capture)
        return PS_OK;
    capture->calls++;
    capture->kind = intent ? intent->kind : PS_INTENT_NONE;
    capture->completion_tag = intent ? intent->completion_tag : 0;
    capture->text[0] = '\0';
    if (intent && intent->kind == PS_INTENT_GCODE)
        snprintf(capture->text, sizeof(capture->text), "%s", intent->data.gcode.text);
    return PS_OK;
}
void capture_setting(ps_ui_setting_kind kind, int32_t value, void *user) {
    setting_capture *capture = user;
    capture->calls++;
    capture->kind = kind;
    capture->value = value;
}
bool capture_action(ps_ui_action action, int32_t arg, void *user) {
    action_capture *capture = user;
    capture->calls++;
    capture->action = action;
    capture->arg = arg;
    return true;
}
void mock_flat_files(ps_ui_model *model, uint8_t count) {
    model->file_count = count;
    for (uint8_t i = 0; i < count; i++) {
        snprintf(model->files[i].name, sizeof(model->files[i].name), "print_%u.gcode",
                 (unsigned)(i + 1));
        snprintf(model->files[i].path, sizeof(model->files[i].path), "print_%u.gcode",
                 (unsigned)(i + 1));
        snprintf(model->files[i].filament_type, sizeof(model->files[i].filament_type), "PLA");
        model->files[i].size = 100000u + (uint64_t)i * 1000u;
        model->files[i].modified = 1700000000 + (int64_t)i * 100;
        model->files[i].minutes = 30u + (uint32_t)i;
        model->files[i].grams = 20.0f + (float)i;
    }
}
