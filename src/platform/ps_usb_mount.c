#include "platform/ps_usb_mount.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

#define PS_USB_MOUNTS_BUFFER 8192

static bool fstype_allowed(const char *field, size_t length) {
    static const char *const types[] = {"vfat", "exfat", "ntfs", "ntfs3", "msdos", "fuseblk"};
    for (size_t index = 0; index < sizeof(types) / sizeof(types[0]); index++) {
        size_t want = strlen(types[index]);
        if (length == want && memcmp(field, types[index], want) == 0) {
            return true;
        }
    }
    return false;
}

static bool mountpoint_allowed(const char *path) {
    static const char *const prefixes[] = {"/mnt/", "/media/", "/run/media/"};
    for (size_t i = 0; i < sizeof(prefixes) / sizeof(prefixes[0]); i++) {
        size_t length = strlen(prefixes[i]);
        if (strncmp(path, prefixes[i], length) != 0 || path[length] == '\0')
            continue;
        const char *segment = path + length;
        for (;;) {
            size_t span = strcspn(segment, "/");
            if (span == 2 && memcmp(segment, "..", 2) == 0)
                return false;
            if (segment[span] == '\0')
                return true;
            segment += span + 1;
        }
    }
    return false;
}

static bool decode_mountpoint(const char *field, size_t length, char *output, size_t capacity) {
    size_t out = 0;
    for (size_t index = 0; index < length; index++) {
        char value = field[index];
        if (value == '\\' && index + 3 < length && field[index + 1] >= '0' &&
            field[index + 1] <= '7' && field[index + 2] >= '0' && field[index + 2] <= '7' &&
            field[index + 3] >= '0' && field[index + 3] <= '7') {
            unsigned decoded = (unsigned)(field[index + 1] - '0') * 64u +
                               (unsigned)(field[index + 2] - '0') * 8u +
                               (unsigned)(field[index + 3] - '0');
            if (decoded == 0 || decoded > 0xFFu) {
                return false;
            }
            value = (char)decoded;
            index += 3;
        }
        if (out + 1 >= capacity) {
            return false;
        }
        output[out++] = value;
    }
    output[out] = '\0';
    return out > 0;
}

bool ps_usb_mount_parse(const char *text, size_t length, char *mount, size_t capacity) {
    const char *line;
    const char *limit;
    bool found = false;
    if (text == NULL || mount == NULL || capacity == 0) {
        return false;
    }
    mount[0] = '\0';
    line = text;
    limit = text + length;
    while (line < limit) {
        const char *newline = memchr(line, '\n', (size_t)(limit - line));
        const char *end = newline != NULL ? newline : limit;
        const char *fields[3];
        size_t field_lengths[3];
        const char *cursor = line;
        size_t count = 0;
        while (cursor < end && count < 3) {
            while (cursor < end && (*cursor == ' ' || *cursor == '\t')) {
                cursor++;
            }
            if (cursor >= end) {
                break;
            }
            fields[count] = cursor;
            while (cursor < end && *cursor != ' ' && *cursor != '\t') {
                cursor++;
            }
            field_lengths[count] = (size_t)(cursor - fields[count]);
            count++;
        }
        if (count == 3 && fstype_allowed(fields[2], field_lengths[2])) {
            char decoded[PS_USB_MOUNT_PATH_MAX];
            if (decode_mountpoint(fields[1], field_lengths[1], decoded, sizeof(decoded)) &&
                mountpoint_allowed(decoded) && strlen(decoded) < capacity) {
                bool internal =
                    (field_lengths[0] >= 11 && memcmp(fields[0], "/dev/mmcblk", 11) == 0) ||
                    (field_lengths[0] >= 9 && memcmp(fields[0], "/dev/nvme", 9) == 0);
                if (!found || !internal) {
                    memcpy(mount, decoded, strlen(decoded) + 1);
                    found = true;
                }
                if (!internal)
                    return true;
            }
        }
        if (newline == NULL) {
            break;
        }
        line = newline + 1;
    }
    return found;
}

static int mount_source_rank(const char *line) {
    char source[PS_USB_MOUNT_PATH_MAX];
    size_t length = strcspn(line, " \t");
    struct stat info;
    char link_path[80], target[512];
    if (!decode_mountpoint(line, length, source, sizeof(source)) || stat(source, &info) != 0 ||
        !S_ISBLK(info.st_mode))
        return 1;
    snprintf(link_path, sizeof(link_path), "/sys/dev/block/%u:%u", major(info.st_rdev),
             minor(info.st_rdev));
    ssize_t got = readlink(link_path, target, sizeof(target) - 1);
    if (got <= 0)
        return 1;
    target[got] = '\0';
    return strstr(target, "/usb") != NULL ? 2 : 0;
}

static void query_mount(bool *present, char *path, size_t capacity) {
    const char *override = getenv("PICOSCREEN_USB_MOUNT");
    *present = false;
    if (capacity > 0) {
        path[0] = '\0';
    }
    if (override != NULL) {
        size_t size = strlen(override);
        if (size == 0 || strcmp(override, "none") == 0 || size >= capacity) {
            return;
        }
        memcpy(path, override, size + 1);
        *present = true;
        return;
    }
    FILE *file = fopen("/proc/self/mounts", "re");
    if (file == NULL)
        return;
    char *text = malloc(PS_USB_MOUNTS_BUFFER);
    if (!text) {
        fclose(file);
        return;
    }
    int best_rank = -1;
    while (fgets(text, PS_USB_MOUNTS_BUFFER, file)) {
        size_t length = strlen(text);
        if (length == PS_USB_MOUNTS_BUFFER - 1 && text[length - 1] != '\n') {
            int c;
            while ((c = fgetc(file)) != '\n' && c != EOF) {
            }
            continue;
        }
        char candidate[PS_USB_MOUNT_PATH_MAX];
        if (ps_usb_mount_parse(text, length, candidate, sizeof(candidate))) {
            int rank = mount_source_rank(text);
            if (rank > best_rank && strlen(candidate) < capacity) {
                memcpy(path, candidate, strlen(candidate) + 1);
                best_rank = rank;
                *present = true;
                if (rank == 2)
                    break;
            }
        }
    }
    free(text);
    fclose(file);
}

void ps_usb_mount_init(ps_usb_mount *mount) {
    if (mount == NULL) {
        return;
    }
    memset(mount, 0, sizeof(*mount));
}

bool ps_usb_mount_poll(ps_usb_mount *state) {
    bool present = false;
    char path[PS_USB_MOUNT_PATH_MAX];
    bool changed;
    if (state == NULL) {
        return false;
    }
    query_mount(&present, path, sizeof(path));
    changed = state->present != present || (present && strcmp(state->mount, path) != 0);
    state->inserted = present && !state->present;
    state->present = present;
    if (present) {
        memset(state->mount, 0, sizeof(state->mount));
        memcpy(state->mount, path, strnlen(path, sizeof(state->mount) - 1));
    } else {
        state->mount[0] = '\0';
    }
    return changed;
}

static bool unmount_path_allowed(const char *path) {
    size_t length;
    size_t index;
    if (path == NULL) {
        return false;
    }
    length = strlen(path);
    if (length == 0 || length >= PS_USB_MOUNT_PATH_MAX) {
        return false;
    }
    if (!mountpoint_allowed(path)) {
        return false;
    }
    for (index = 0; index < length; index++) {
        unsigned char character = (unsigned char)path[index];
        if (character < 0x20u || character == 0x7fu) {
            return false;
        }
    }
    return true;
}

ps_err_t ps_usb_unmount(const char *mount_path) {
    if (!unmount_path_allowed(mount_path)) {
        return PS_ERR_INVALID;
    }
    if (umount2(mount_path, 0) == 0) {
        return PS_OK;
    }
    switch (errno) {
    case EINVAL:
        return PS_ERR_INVALID;
    case EBUSY:
        return PS_ERR_BUSY;
    case ENOENT:
    case ENODEV:
        return PS_ERR_INVALID;
    default:
        return PS_ERR_IO;
    }
}
