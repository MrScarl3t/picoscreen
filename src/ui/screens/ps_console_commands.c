#include "ui/screens/ps_console_commands.h"

#include <ctype.h>
#include <string.h>

#include "net/ps_session.h"
#include "ui/ps_subjects.h"
#include "ui/screens/ps_console_autocomplete.h"

#define MACRO_PREFIX "gcode_macro "
#define MACRO_PREFIX_LEN (sizeof(MACRO_PREFIX) - 1)

_Static_assert(PS_COMMAND_NAME_MAX >= PS_OBJECT_NAME_MAX - MACRO_PREFIX_LEN,
               "Command names must fit discovered macros");

typedef struct pending_command {
    uint32_t tag;
    char name[PS_COMMAND_NAME_MAX];
} pending_command;

static ps_command_usage s_local_usage;
static ps_command_usage *s_usage = &s_local_usage;
static void (*s_changed)(void *);
static void *s_context;
static pending_command s_pending[1 + PS_CMD_QUEUE_MAX];

static bool macro_available(const ps_ui_model *model, const char *name) {
    if (!model || name[0] == '_')
        return false;
    for (uint16_t i = 0; i < model->caps.object_count && i < PS_MAX_OBJECTS; i++) {
        const char *object = model->caps.objects[i];
        char normalized[PS_COMMAND_NAME_MAX];
        if (strncmp(object, MACRO_PREFIX, MACRO_PREFIX_LEN) == 0 &&
            memchr(object, '\0', PS_OBJECT_NAME_MAX) &&
            ps_command_name_normalize(normalized, object + MACRO_PREFIX_LEN) &&
            strcmp(name, normalized) == 0)
            return true;
    }
    return false;
}

/* Traditional G-code permits arguments immediately after the numeric opcode. */
static size_t opcode_length(const char *name) {
    if (name[0] != 'G' && name[0] != 'M' && name[0] != 'T')
        return 0;
    size_t i = 1;
    while (name[i] >= '0' && name[i] <= '9')
        i++;
    return i > 1 && i <= 5 ? i : 0;
}

static bool available(const ps_ui_model *model, const char *name) {
    size_t opcode = opcode_length(name);
    return (opcode && name[opcode] == '\0') || ps_console_autocomplete_is_command(name) ||
           macro_available(model, name);
}

static bool command_name(const ps_command_intent *intent, const ps_ui_model *model,
                         char name[PS_COMMAND_NAME_MAX]) {
    if (!intent || intent->kind != PS_INTENT_GCODE || intent->data.gcode.truncated)
        return false;
    const char *text = intent->data.gcode.text;
    if (!memchr(text, '\0', PS_GCODE_MAX) || strpbrk(text, "\r\n"))
        return false;
    while (isspace((unsigned char)*text))
        text++;
    size_t length = strcspn(text, " \t\v\f;#");
    char token[PS_GCODE_MAX];
    memcpy(token, text, length);
    token[length] = '\0';
    if (ps_command_name_normalize(name, token) && available(model, name))
        return true;
    /* A full macro name takes precedence over a compact traditional command. */
    if (token[0] >= 'a' && token[0] <= 'z')
        token[0] = (char)(token[0] - 'a' + 'A');
    size_t opcode = opcode_length(token);
    if (!opcode || !((token[opcode] >= 'A' && token[opcode] <= 'Z') ||
                     (token[opcode] >= 'a' && token[opcode] <= 'z')))
        return false;
    token[opcode] = '\0';
    return ps_command_name_normalize(name, token);
}

void ps_console_commands_attach(ps_command_usage *usage, void (*changed)(void *), void *context) {
    ps_console_commands_cancel_pending();
    s_usage = usage ? usage : &s_local_usage;
    s_changed = changed;
    s_context = context;
    if (ps_subj_console_commands)
        lv_subject_notify(ps_subj_console_commands);
}

void ps_console_commands_cancel_pending(void) {
    memset(s_pending, 0, sizeof(s_pending));
}

uint32_t ps_console_command_begin(const ps_command_intent *intent, const ps_ui_model *model,
                                  uint32_t tag) {
    if (!tag)
        return 0;
    for (size_t i = 0; i < sizeof(s_pending) / sizeof(s_pending[0]); i++) {
        pending_command *pending = &s_pending[i];
        if (pending->tag == 0) {
            if (!command_name(intent, model, pending->name))
                return 0;
            pending->tag = tag;
            return tag;
        }
    }
    return 0;
}

void ps_console_command_completed(uint32_t tag, ps_err_t error) {
    if (!tag)
        return;
    for (size_t i = 0; i < sizeof(s_pending) / sizeof(s_pending[0]); i++) {
        pending_command *pending = &s_pending[i];
        if (pending->tag != tag)
            continue;
        pending->tag = 0;
        if (error == PS_OK && ps_command_usage_record(s_usage, pending->name)) {
            if (s_changed)
                s_changed(s_context);
            if (ps_subj_console_commands)
                lv_subject_notify(ps_subj_console_commands);
        }
        return;
    }
}

uint8_t ps_console_commands_rank(const ps_ui_model *model,
                                 const char *names[PS_CONSOLE_QUICK_MAX]) {
    uint8_t count = 0;
    for (uint8_t i = 0; i < s_usage->count && count < PS_CONSOLE_QUICK_MAX; i++) {
        const char *name = s_usage->entries[i].name;
        if (available(model, name))
            names[count++] = name;
    }
    return count;
}
