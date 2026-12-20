/*
 * Purpose: Launch the installed updater through a validated helper descriptor.
 * Ownership: Closes parent descriptors and returns the direct child to its caller.
 * Threading: Single poll-loop owner. The fork child only prepares stdio and execs.
 * Lifetime: The checked helper descriptor survives exec for the shell to read.
 * Related: ps_app_self_update_install.c, packaging/picoscreen-self-update.sh.
 */
#define _XOPEN_SOURCE 700
#include "app/ps_app_self_update_install.h"

#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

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

static bool trusted_mode(const struct stat *info, bool allow_sticky) {
    bool trusted_owner = info->st_uid == geteuid() || info->st_uid == 0;
    return trusted_owner &&
           (!(info->st_mode & (S_IWGRP | S_IWOTH)) || (allow_sticky && (info->st_mode & S_ISVTX)));
}

static int open_trusted_dir(int parent, const char *path, bool allow_sticky) {
    int fd = openat(parent, path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    struct stat info;
    if (fd >= 0 && (fstat(fd, &info) != 0 || !trusted_mode(&info, allow_sticky))) {
        close(fd);
        return -1;
    }
    return fd;
}

static int open_prefix(char *prefix) {
    int parent = open_trusted_dir(AT_FDCWD, "/", true);
    for (char *part = prefix + 1; parent >= 0;) {
        char *end = strchr(part, '/');
        if (end)
            *end = '\0';
        int next = open_trusted_dir(parent, part, end != NULL);
        close(parent);
        if (!end)
            return next;
        *end = '/';
        part = end + 1;
        parent = next;
    }
    return -1;
}

static int open_helper(char *prefix, size_t prefix_size, char *helper, size_t helper_size) {
    static const char suffix[] = "/bin/picoscreen";
    ssize_t length = readlink("/proc/self/exe", prefix, prefix_size - 1);
    if (length <= (ssize_t)(sizeof(suffix) - 1) || (size_t)length == prefix_size - 1) {
        return -1;
    }
    prefix[length] = '\0';
    char *tail = prefix + length - (sizeof(suffix) - 1);
    if (strcmp(tail, suffix)) {
        return -1;
    }
    *tail = '\0';
    int bytes = snprintf(helper, helper_size, "%s/bin/picoscreen-self-update.sh", prefix);
    if (!absolute_path(prefix, prefix_size) || bytes <= 0 || (size_t)bytes >= helper_size)
        return -1;
    int prefix_fd = open_prefix(prefix);
    if (prefix_fd < 0)
        return -1;
    int bin_fd = open_trusted_dir(prefix_fd, "bin", false);
    close(prefix_fd);
    if (bin_fd < 0)
        return -1;
    int fd =
        openat(bin_fd, "picoscreen-self-update.sh", O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
    close(bin_fd);
    struct stat info;
    if (fd >= 0 && (fstat(fd, &info) != 0 || !S_ISREG(info.st_mode) || !(info.st_mode & S_IXUSR) ||
                    !trusted_mode(&info, false))) {
        close(fd);
        return -1;
    }
    return fd;
}

static void run_helper(int helper_fd, char *const argv[]) {
    char *const env[] = {"PATH=/usr/sbin:/usr/bin:/sbin:/bin", "LC_ALL=C", NULL};
    /* A shebang fexecve rewrites $0 to an fd pathname. Older helpers need the
     * installation path in $0, so source the checked descriptor via POSIX sh. */
    if (dup2(helper_fd, 3) < 0 || fcntl(3, F_SETFD, 0) < 0)
        _exit(126);
    if (helper_fd != 3)
        close(helper_fd);
    int null_fd = open("/dev/null", O_RDWR);
    if (null_fd < 0 || dup2(null_fd, STDIN_FILENO) < 0 || dup2(null_fd, STDOUT_FILENO) < 0 ||
        dup2(null_fd, STDERR_FILENO) < 0) {
        _exit(126);
    }
    if (null_fd > STDERR_FILENO) {
        close(null_fd);
    }
    execve("/bin/sh", argv, env);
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
    int helper_fd = open_helper(prefix, sizeof(prefix), helper, sizeof(helper));
    if (helper_fd < 0) {
        return PS_ERR_UNSUPPORTED;
    }
    snprintf(port, sizeof(port), "%u", (unsigned)current->port);
    snprintf(confirmed, sizeof(confirmed), "%" PRId64, now);
    snprintf(policy, sizeof(policy), "%s%s", current->policy_optional ? "?" : "",
             current->policy_path);
    const ps_app_self_update_release *r = &current->release;
    char *const argv[] = {"sh",
                          "-c",
                          ". /proc/self/fd/3",
                          helper,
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
        run_helper(helper_fd, argv);
    }
    close(helper_fd);
    if (pid < 0) {
        return PS_ERR_IO;
    }
    confirmation->pending = false;
    *child = pid;
    return PS_OK;
}
