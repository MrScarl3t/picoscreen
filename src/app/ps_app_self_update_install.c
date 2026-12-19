#include "app/ps_app_self_update_install.h"

#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "app/ps_app_self_update_manifest.h"
#include "yyjson.h"

#define PRINT_SAMPLE_MAX_AGE_MS 1500
#define PRINT_RESPONSE_MAX 8192u

static yyjson_val *unique_field(yyjson_val *obj, const char *name) {
    yyjson_val *key, *child, *found = NULL;
    size_t i, n;
    yyjson_obj_foreach(obj, i, n, key, child) {
        if (yyjson_equals_str(key, name)) {
            if (found) {
                return NULL;
            }
            found = child;
        }
    }
    return found;
}

bool ps_app_update_print_sample_parse(const char *body, size_t size, uint16_t port,
                                      int64_t request_ms, ps_app_update_print_sample *sample) {
    if (!sample) {
        return false;
    }
    *sample = (ps_app_update_print_sample){0};
    if (!body || !size || size > PRINT_RESPONSE_MAX || !port || request_ms <= 0) {
        return false;
    }
    yyjson_doc *doc = yyjson_read(body, size, 0);
    if (!doc) {
        return false;
    }
    yyjson_val *root = yyjson_doc_get_root(doc);
    yyjson_val *status = unique_field(unique_field(root, "result"), "status");
    yyjson_val *webhooks = unique_field(unique_field(status, "webhooks"), "state");
    yyjson_val *print = unique_field(unique_field(status, "print_stats"), "state");
    sample->request_ms = request_ms;
    sample->port = port;
    sample->idle = yyjson_equals_str(webhooks, "ready") &&
                   (yyjson_equals_str(print, "standby") || yyjson_equals_str(print, "ready") ||
                    yyjson_equals_str(print, "complete") || yyjson_equals_str(print, "cancelled") ||
                    yyjson_equals_str(print, "canceled"));
    yyjson_doc_free(doc);
    return sample->idle;
}

static bool age_allowed(int64_t at, int64_t now, int64_t limit) {
    return at > 0 && now >= at && now - at <= limit;
}

static bool hex_string(const char *s, size_t length) {
    return strnlen(s, length + 1) == length && strspn(s, "0123456789abcdef") == length;
}

static ps_err_t offer_allowed(const ps_app_update_offer *offer, int64_t now, bool *unknown) {
    if (!offer || !unknown) {
        return PS_ERR_INVALID;
    }
    if (!offer->policy_allowed || !ps_app_update_policy_path_valid(offer->policy_path)) {
        return PS_ERR_READ_ONLY;
    }
    if (!offer->generation ||
        !age_allowed(offer->checked_ms, now, PS_APP_UPDATE_OFFER_MAX_AGE_MS)) {
        return PS_ERR_STALE;
    }
    const ps_app_self_update_release *r = &offer->release;
    if (!offer->port || !ps_update_channel_name(offer->channel) ||
        strnlen(r->isa, sizeof(r->isa)) == sizeof(r->isa) ||
        strnlen(r->tier, sizeof(r->tier)) == sizeof(r->tier) ||
        !ps_app_update_manifest_isa(r->isa) || !ps_app_update_manifest_tier(r->tier) ||
        strnlen(r->version, sizeof(r->version)) == sizeof(r->version) ||
        ps_update_version_compare(r->version, r->version) != 0 || !hex_string(r->commit, 40) ||
        !hex_string(r->tar_sha256, 64) ||
        strnlen(offer->manifest_url, sizeof(offer->manifest_url)) == sizeof(offer->manifest_url) ||
        (offer->manifest_url[0] && !ps_app_update_manifest_https_url(offer->manifest_url))) {
        return PS_ERR_INVALID;
    }
    int order =
        strnlen(r->installed_version, sizeof(r->installed_version)) == sizeof(r->installed_version)
            ? 2
            : ps_update_version_compare(r->installed_version, r->version);
    *unknown = order == 2 || !hex_string(r->installed_commit, 40);
    if (order == 1 || (order == 0 && !*unknown && !strcmp(r->installed_commit, r->commit))) {
        return PS_ERR_UNSUPPORTED;
    }
    return PS_OK;
}

static ps_err_t sample_allowed(const ps_app_update_print_sample *sample, uint16_t port,
                               int64_t now) {
    if (!sample || sample->port != port ||
        !age_allowed(sample->request_ms, now, PRINT_SAMPLE_MAX_AGE_MS)) {
        return PS_ERR_STALE;
    }
    return sample->idle ? PS_OK : PS_ERR_BUSY;
}

ps_err_t ps_app_update_prepare(const ps_app_update_offer *offer,
                               const ps_app_update_print_sample *sample, int64_t now,
                               ps_app_update_confirmation *out) {
    bool unknown;
    if (!out) {
        return PS_ERR_INVALID;
    }
    *out = (ps_app_update_confirmation){0};
    ps_err_t error = offer_allowed(offer, now, &unknown);
    if (error == PS_OK) {
        error = sample_allowed(sample, offer->port, now);
    }
    if (error == PS_OK) {
        out->offer = *offer;
        out->opened_ms = now;
        out->requires_unknown_consent = unknown;
        out->pending = true;
    }
    return error;
}

bool ps_app_update_offer_same(const ps_app_update_offer *a, const ps_app_update_offer *b) {
    return a && b && a->policy_allowed == b->policy_allowed &&
           a->policy_optional == b->policy_optional && a->generation == b->generation &&
           a->checked_ms == b->checked_ms && a->channel == b->channel && a->port == b->port &&
           !strncmp(a->manifest_url, b->manifest_url, sizeof(a->manifest_url)) &&
           !strncmp(a->policy_path, b->policy_path, sizeof(a->policy_path)) &&
           !memcmp(&a->release, &b->release, sizeof(a->release));
}

ps_err_t ps_app_update_confirm(ps_app_update_confirmation *confirmation,
                               const ps_app_update_offer *current,
                               const ps_app_update_print_sample *fresh, int64_t now,
                               bool allow_unknown) {
    bool unknown;
    if (!confirmation || !confirmation->pending) {
        return PS_ERR_STALE;
    }
    ps_err_t error = offer_allowed(current, now, &unknown);
    if (error != PS_OK || !ps_app_update_offer_same(&confirmation->offer, current) ||
        !age_allowed(confirmation->opened_ms, now, PS_APP_UPDATE_OFFER_MAX_AGE_MS)) {
        confirmation->pending = false;
        return error == PS_OK ? PS_ERR_STALE : error;
    }
    error = sample_allowed(fresh, current->port, now);
    if (error != PS_OK || fresh->request_ms < confirmation->opened_ms) {
        return error == PS_OK ? PS_ERR_STALE : error;
    }
    return unknown && !allow_unknown ? PS_ERR_CONFIRM_REQUIRED : PS_OK;
}

static bool absolute_path(const char *path, size_t limit) {
    if (!path || path[0] != '/' || !path[1] || strnlen(path, limit) == limit) {
        return false;
    }
    for (const char *p = path; *p; ++p) {
        if ((unsigned char)*p < 32 || (unsigned char)*p == 127) {
            return false;
        }
    }
    return true;
}

bool ps_app_update_policy_path_valid(const char *path) {
    return absolute_path(path, PS_POLICY_PATH_MAX);
}

static bool helper_path(char *prefix, size_t prefix_size, char *helper, size_t helper_size) {
    static const char suffix[] = "/bin/picoscreen";
    ssize_t length = readlink("/proc/self/exe", prefix, prefix_size - 1);
    if (length <= (ssize_t)(sizeof(suffix) - 1) || (size_t)length == prefix_size - 1) {
        return false;
    }
    prefix[length] = '\0';
    char *tail = prefix + length - (sizeof(suffix) - 1);
    if (strcmp(tail, suffix)) {
        return false;
    }
    *tail = '\0';
    int bytes = snprintf(helper, helper_size, "%s/bin/picoscreen-self-update.sh", prefix);
    struct stat mode;
    return absolute_path(prefix, prefix_size) && bytes > 0 && (size_t)bytes < helper_size &&
           !lstat(helper, &mode) && S_ISREG(mode.st_mode) && (mode.st_mode & S_IXUSR) &&
           !(mode.st_mode & (S_IWGRP | S_IWOTH)) && (mode.st_uid == geteuid() || mode.st_uid == 0);
}

static void run_helper(const char *helper, char *const argv[]) {
    char *const env[] = {"PATH=/usr/sbin:/usr/bin:/sbin:/bin", "LC_ALL=C", NULL};
    int null_fd = open("/dev/null", O_RDWR);
    if (null_fd < 0 || dup2(null_fd, STDIN_FILENO) < 0 || dup2(null_fd, STDOUT_FILENO) < 0 ||
        dup2(null_fd, STDERR_FILENO) < 0) {
        _exit(126);
    }
    if (null_fd > STDERR_FILENO) {
        close(null_fd);
    }
    execve(helper, argv, env);
    _exit(127);
}

ps_err_t ps_app_update_launch(ps_app_update_confirmation *confirmation,
                              const ps_app_update_offer *current,
                              const ps_app_update_print_sample *fresh, int64_t now,
                              bool allow_unknown, pid_t *child) {
    if (!child || *child != 0) {
        return PS_ERR_BUSY;
    }
    ps_err_t error = ps_app_update_confirm(confirmation, current, fresh, now, allow_unknown);
    if (error != PS_OK) {
        return error;
    }
    char prefix[1024], helper[1088], port[6], confirmed[24], policy[PS_POLICY_PATH_MAX + 1];
    if (!helper_path(prefix, sizeof(prefix), helper, sizeof(helper))) {
        return PS_ERR_UNSUPPORTED;
    }
    snprintf(port, sizeof(port), "%u", (unsigned)current->port);
    snprintf(confirmed, sizeof(confirmed), "%" PRId64, now);
    snprintf(policy, sizeof(policy), "%s%s", current->policy_optional ? "?" : "",
             current->policy_path);
    const ps_app_self_update_release *r = &current->release;
    char *const argv[] = {helper,
                          "--launch",
                          prefix,
                          policy,
                          port,
                          confirmed,
                          (char *)ps_update_channel_name(current->channel),
                          (char *)r->isa,
                          (char *)r->tier,
                          (char *)r->version,
                          (char *)r->commit,
                          (char *)r->tar_sha256,
                          current->manifest_url[0] ? (char *)current->manifest_url : "-",
                          confirmation->requires_unknown_consent ? "allow-unknown" : "known",
                          NULL};
    pid_t pid = fork();
    if (pid == 0) {
        run_helper(helper, argv);
    }
    if (pid < 0) {
        return PS_ERR_IO;
    }
    confirmation->pending = false;
    *child = pid;
    return PS_OK;
}
