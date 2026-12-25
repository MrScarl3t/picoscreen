#include "app/ps_app_self_update_manifest.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "net/ps_self_update.h"
#include "ps_build_config.h"

#define INFO_MAX 2048u

static bool field(const char *info, size_t length, const char *key, char *out, size_t capacity) {
    size_t key_length = strlen(key);
    bool found = false;
    for (const char *end = info + length, *line = info; line < end;) {
        const char *newline = memchr(line, '\n', (size_t)(end - line));
        const char *tail = newline ? newline : end;
        size_t bytes = (size_t)(tail - line);
        if (bytes > key_length && line[key_length] == '=' && !memcmp(line, key, key_length)) {
            size_t value_length = bytes - key_length - 1;
            if (found || value_length == 0 || value_length >= capacity) {
                return false;
            }
            memcpy(out, line + key_length + 1, value_length);
            out[value_length] = '\0';
            found = true;
        }
        line = newline ? newline + 1 : end;
    }
    return found;
}

static bool hex_string(const char *text, size_t length) {
    return strlen(text) == length && strspn(text, "0123456789abcdef") == length;
}

static const char *normalize_isa(const char *isa) {
    if (!isa) {
        return NULL;
    }
    if (!strcmp(isa, "armv7l") || !strcmp(isa, "armv7a")) {
        isa = "armv7";
    } else if (!strcmp(isa, "arm64")) {
        isa = "aarch64";
    } else if (!strcmp(isa, "amd64")) {
        isa = "x86_64";
    } else if (!strcmp(isa, "mipsle")) {
        isa = "mipsel";
    }
    return ps_app_update_manifest_isa(isa);
}

bool ps_app_update_identity_parse(const char *info, size_t length, const char *isa,
                                  const char *build_tier, ps_app_update_identity *out) {
    ps_app_update_identity parsed = {0};
    char info_isa[8], info_tier[12];
    isa = normalize_isa(isa);
    build_tier = ps_app_update_manifest_tier(build_tier);
    if (!info || length == 0 || length > INFO_MAX || memchr(info, '\0', length) || !isa ||
        !build_tier || !out ||
        !field(info, length, "version", parsed.version, sizeof(parsed.version)) ||
        !field(info, length, "commit", parsed.commit, sizeof(parsed.commit)) ||
        !field(info, length, "binary_sha256", parsed.binary_sha256, sizeof(parsed.binary_sha256)) ||
        !field(info, length, "isa", info_isa, sizeof(info_isa)) || strcmp(info_isa, isa) ||
        !field(info, length, "tier", info_tier, sizeof(info_tier)) ||
        (strcmp(info_tier, build_tier) &&
         (strcmp(info_tier, "full-custom") || strcmp(build_tier, "full"))) ||
        ps_update_version_compare(parsed.version, parsed.version) != 0 ||
        !hex_string(parsed.commit, 40) || !hex_string(parsed.binary_sha256, 64)) {
        return false;
    }
    parsed.isa = ps_app_update_manifest_isa(info_isa);
    parsed.tier = ps_app_update_manifest_tier(info_tier);
    *out = parsed;
    return true;
}

static bool read_build_info(const char *isa, const char *build_tier, ps_app_update_identity *out) {
    char path[1024], info[INFO_MAX + 1];
    static const char name[] = "BUILD-INFO";
    isa = normalize_isa(isa);
    build_tier = ps_app_update_manifest_tier(build_tier);
    if (!isa || !build_tier) {
        return false;
    }
    ssize_t length = readlink("/proc/self/exe", path, sizeof(path) - 1);
    if (length <= 0 || (size_t)length == sizeof(path) - 1) {
        return false;
    }
    path[length] = '\0';
    char *slash = strrchr(path, '/');
    if (!slash || (size_t)(slash + 1 - path) + sizeof(name) > sizeof(path)) {
        return false;
    }
    memcpy(slash + 1, name, sizeof(name));
    int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    struct stat stats;
    if (fd < 0) {
        return false;
    }
    if (fstat(fd, &stats) || !S_ISREG(stats.st_mode) || stats.st_size <= 0 ||
        stats.st_size > INFO_MAX) {
        close(fd);
        return false;
    }
    size_t used = 0;
    while (used < sizeof(info)) {
        ssize_t bytes = read(fd, info + used, sizeof(info) - used);
        if (bytes < 0 && errno == EINTR) {
            continue;
        }
        if (bytes <= 0) {
            close(fd);
            return bytes == 0 && ps_app_update_identity_parse(info, used, isa, build_tier, out);
        }
        used += (size_t)bytes;
    }
    close(fd);
    return false;
}

static bool differs_from_running(const ps_app_update_identity *disk) {
    return strcmp(disk->version, PS_VERSION) != 0 || strcmp(disk->commit, PS_BUILD_COMMIT) != 0;
}

bool ps_app_update_identity_read(const char *isa, const char *build_tier,
                                 ps_app_update_identity *out) {
    if (!out)
        return false;
    const char *running_isa = normalize_isa(isa);
    const char *running_tier = ps_app_update_manifest_tier(build_tier);
    if (read_build_info(isa, build_tier, out)) {
        /* A different disk build must not be verified against this executable's
         * digest; expose only the running identity and mark it unverified. */
        if (differs_from_running(out)) {
            memset(out->version, 0, sizeof(out->version));
            memcpy(out->version, PS_VERSION, sizeof(PS_VERSION));
            memset(out->commit, 0, sizeof(out->commit));
            memset(out->binary_sha256, 0, sizeof(out->binary_sha256));
            out->isa = running_isa ? running_isa : isa;
            out->tier = running_tier ? running_tier : build_tier;
            return false;
        }
        return true;
    }
    *out = (ps_app_update_identity){.version = PS_VERSION,
                                    .isa = running_isa ? running_isa : isa,
                                    .tier = running_tier ? running_tier : build_tier};
    return false;
}

bool ps_app_update_identity_restart_required(const char *isa, const char *build_tier) {
    ps_app_update_identity disk;
    return read_build_info(isa, build_tier, &disk) && differs_from_running(&disk);
}

bool ps_app_update_identity_matches(const ps_app_update_identity *identity, const char *hash_output,
                                    size_t length) {
    return identity && hash_output && length > 65 && hash_output[64] == ' ' &&
           (hash_output[65] == ' ' || hash_output[65] == '*') &&
           !memcmp(identity->binary_sha256, hash_output, 64);
}
