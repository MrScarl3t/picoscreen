#include "ui/screens/ps_print_folder_state.h"
#include <stdio.h>
#include <string.h>

static char s_current[PS_UI_PATH_MAX];
const char *ps_print_file_path(const ps_ui_file *file) {
    return file->path[0] != '\0' ? file->path : file->name;
}

static const char *path_dir(const char *path, size_t *len_out) {
    const char *slash = strrchr(path, '/');
    size_t len = slash ? (size_t)(slash - path) : 0;
    if (len_out)
        *len_out = len;
    return path;
}

static bool current_exists(const ps_ui_model *m) {
    size_t len = strlen(s_current);
    if (len == 0)
        return true;
    for (uint8_t i = 0; i < m->file_count && i < PS_UI_FILES_MAX; i++) {
        const char *path = ps_print_file_path(&m->files[i]);
        if (strncmp(path, s_current, len) == 0 && path[len] == '/')
            return true;
    }
    return false;
}

void ps_print_folders_sync(const ps_ui_model *m) {
    if (!m) {
        s_current[0] = '\0';
        return;
    }
    if (!current_exists(m))
        s_current[0] = '\0';
}

const char *ps_print_folder_current(void) {
    return s_current;
}

bool ps_print_folder_direct(const ps_ui_file *file) {
    size_t len = 0;
    const char *path;
    if (!file)
        return false;
    path = ps_print_file_path(file);
    (void)path_dir(path, &len);
    return len == strlen(s_current) && strncmp(path, s_current, len) == 0;
}

void ps_print_folder_set_depth(int depth) {
    int seen = 1;
    if (depth <= 0) {
        s_current[0] = '\0';
        return;
    }
    for (size_t i = 0; s_current[i] != '\0'; i++) {
        if (s_current[i] == '/' && ++seen > depth) {
            s_current[i] = '\0';
            return;
        }
    }
}

bool ps_print_folder_enter(const char *name) {
    char next[PS_UI_PATH_MAX + PS_NAME_MAX + 1];
    if (s_current[0] != '\0')
        snprintf(next, sizeof(next), "%s/%s", s_current, name);
    else
        snprintf(next, sizeof(next), "%s", name);
    size_t next_len = strlen(next);
    if (next_len >= sizeof(s_current))
        return false;
    memcpy(s_current, next, next_len + 1);
    return true;
}
