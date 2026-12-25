#include "app/ps_app_self_update.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include "app/ps_app_self_update_manifest.h"

#define CHANNEL_BASE "https://mrscarl3t.github.io/picoscreen/channels/"
#define DOWNLOAD_TIMEOUT_MS 16000
#define HASH_TIMEOUT_MS 5000
#define REAP_RETRY_MS 10

struct ps_app_self_update_check {
    char body[PS_UPDATE_MANIFEST_MAX + 1];
    size_t used;
    int fd;
    pid_t pid;
    int64_t deadline, reap_at;
    const char *isa, *tier;
    ps_update_channel channel;
    ps_err_t error;
    ps_app_update_identity identity;
    char url[2049];
    char executable[64];
    bool hashing, killed;
};

static void run_child(int read_fd, int write_fd, ps_app_self_update_check *job) {
    int devnull = open("/dev/null", O_RDWR);
    char *const argv[] = {"curl",
                          "-q",
                          "--fail",
                          "--silent",
                          "--globoff",
                          "--location",
                          "--proto",
                          "=https",
                          "--proto-redir",
                          "=https",
                          "--max-redirs",
                          "3",
                          "--connect-timeout",
                          "5",
                          "--max-time",
                          "15",
                          "--max-filesize",
                          "16384",
                          "--url",
                          job->url,
                          NULL};
    char *const hash_argv[] = {"sha256sum", job->executable, NULL};
    char *const clean_env[] = {"PATH=/usr/bin:/bin", "LC_ALL=C", NULL};
    close(read_fd);
    if (devnull < 0 || dup2(devnull, STDIN_FILENO) < 0 || dup2(devnull, STDERR_FILENO) < 0 ||
        dup2(write_fd, STDOUT_FILENO) < 0) {
        _exit(126);
    }
    if (devnull > STDERR_FILENO) {
        close(devnull);
    }
    if (write_fd > STDERR_FILENO) {
        close(write_fd);
    }
    if (job->hashing) {
        execve("/usr/bin/sha256sum", hash_argv, clean_env);
        execve("/bin/sha256sum", hash_argv, clean_env);
    } else {
        execve("/usr/bin/curl", argv, clean_env);
        execve("/bin/curl", argv, clean_env);
    }
    _exit(127);
}

static ps_err_t start_child(ps_app_self_update_check *job, int64_t now) {
    int fds[2];
    if (pipe(fds) != 0) {
        return PS_ERR_IO;
    }
    if (fds[0] <= STDERR_FILENO || fds[1] <= STDERR_FILENO ||
        fcntl(fds[0], F_SETFL, O_NONBLOCK) < 0 || fcntl(fds[0], F_SETFD, FD_CLOEXEC) < 0 ||
        fcntl(fds[1], F_SETFD, FD_CLOEXEC) < 0) {
        close(fds[0]);
        close(fds[1]);
        return PS_ERR_IO;
    }
    pid_t pid = fork();
    if (pid == 0) {
        run_child(fds[0], fds[1], job);
    }
    close(fds[1]);
    if (pid < 0) {
        close(fds[0]);
        return PS_ERR_IO;
    }
    job->fd = fds[0];
    job->pid = pid;
    job->deadline = now + (job->hashing ? HASH_TIMEOUT_MS : DOWNLOAD_TIMEOUT_MS);
    job->used = 0;
    job->reap_at = 0;
    job->killed = false;
    job->error = PS_OK;
    return PS_OK;
}

ps_err_t ps_app_self_update_begin(ps_app_self_update_check **check, ps_update_channel channel,
                                  const char *url, const char *isa, const char *tier, int64_t now) {
    char fallback[128];
    if (!check || !ps_update_channel_name(channel) || now < 0) {
        return PS_ERR_INVALID;
    }
    if (*check) {
        return PS_ERR_BUSY;
    }
    if (isa && (strcmp(isa, "armv7l") == 0 || strcmp(isa, "armv7a") == 0)) {
        isa = "armv7";
    } else if (isa && strcmp(isa, "arm64") == 0) {
        isa = "aarch64";
    } else if (isa && strcmp(isa, "amd64") == 0) {
        isa = "x86_64";
    } else if (isa && strcmp(isa, "mipsle") == 0) {
        isa = "mipsel";
    }
    isa = ps_app_update_manifest_isa(isa);
    tier = ps_app_update_manifest_tier(tier);
    if (!isa || !tier) {
        return PS_ERR_UNSUPPORTED;
    }
    if (!url || !url[0]) {
        if (!ps_update_manifest_url(CHANNEL_BASE, channel, fallback, sizeof(fallback))) {
            return PS_ERR_INVALID;
        }
        url = fallback;
    }
    if (!ps_app_update_manifest_https_url(url)) {
        return PS_ERR_INVALID;
    }
    ps_app_self_update_check *job = calloc(1, sizeof(*job));
    if (!job) {
        return PS_ERR_NOMEM;
    }
    job->channel = channel;
    job->isa = isa;
    job->tier = tier;
    memcpy(job->url, url, strlen(url) + 1);
    job->hashing = ps_app_update_identity_read(isa, tier, &job->identity);
    snprintf(job->executable, sizeof(job->executable), "/proc/%ld/exe", (long)getpid());
    ps_err_t error = start_child(job, now);
    if (error != PS_OK) {
        free(job);
        return error;
    }
    *check = job;
    return PS_OK;
}

static void close_output(ps_app_self_update_check *job) {
    if (job->fd >= 0) {
        close(job->fd);
        job->fd = -1;
    }
}

static void drain_output(ps_app_self_update_check *job) {
    while (job->fd >= 0 && job->error == PS_OK) {
        ssize_t got = read(job->fd, job->body + job->used, sizeof(job->body) - job->used);
        if (got > 0) {
            job->used += (size_t)got;
            if (job->used > PS_UPDATE_MANIFEST_MAX)
                job->error = PS_ERR_TOO_LARGE;
        } else if (got == 0) {
            close_output(job);
        } else if (errno != EINTR) {
            if (errno != EAGAIN && errno != EWOULDBLOCK)
                job->error = PS_ERR_IO;
            break;
        }
    }
}

int ps_app_self_update_fd(const ps_app_self_update_check *check) {
    return check ? check->fd : -1;
}

int64_t ps_app_self_update_deadline(const ps_app_self_update_check *check) {
    if (!check)
        return 0;
    if (check->reap_at > 0 && (check->killed || check->reap_at < check->deadline))
        return check->reap_at;
    return check->deadline;
}

ps_err_t ps_app_self_update_poll(ps_app_self_update_check **check, int64_t now,
                                 ps_app_self_update_release *release) {
    int status;
    if (!check || !*check || !release) {
        return PS_ERR_INVALID;
    }
    ps_app_self_update_check *job = *check;
    drain_output(job);
    if (job->error == PS_OK && (now < 0 || now >= job->deadline)) {
        job->error = PS_ERR_TIMEOUT;
    }
    if (job->error != PS_OK && !job->killed) {
        close_output(job);
        kill(job->pid, SIGKILL);
        job->killed = true;
    }
    if (job->fd >= 0) {
        return PS_ERR_INCOMPLETE;
    }
    pid_t reaped = waitpid(job->pid, &status, WNOHANG);
    if (reaped == 0 || (reaped < 0 && errno == EINTR)) {
        job->reap_at = now < 0 ? 0 : now + REAP_RETRY_MS;
        return PS_ERR_INCOMPLETE;
    }
    ps_err_t error = job->error;
    if (job->hashing && error == PS_OK) {
        if (reaped < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
            error = PS_ERR_IO;
        } else if (!ps_app_update_identity_matches(&job->identity, job->body, job->used)) {
            error = PS_ERR_PROTOCOL;
        } else {
            job->tier = job->identity.tier;
            job->hashing = false;
            error = start_child(job, now);
            if (error == PS_OK)
                return PS_ERR_INCOMPLETE;
        }
        goto done;
    }
    if (error == PS_OK) {
        if (reaped < 0 || !WIFEXITED(status)) {
            error = PS_ERR_IO;
        } else if (WEXITSTATUS(status) == 127) {
            error = PS_ERR_UNSUPPORTED;
        } else if (WEXITSTATUS(status) == 28) {
            error = PS_ERR_TIMEOUT;
        } else if (WEXITSTATUS(status) != 0) {
            error = WEXITSTATUS(status) == 63 ? PS_ERR_TOO_LARGE : PS_ERR_HTTP;
        } else {
            error = ps_app_self_update_parse(job->body, job->used, job->channel, job->isa,
                                             job->tier, release);
        }
    }
done:
    if (error == PS_OK) {
        snprintf(release->isa, sizeof(release->isa), "%s", job->isa);
        snprintf(release->tier, sizeof(release->tier), "%s", job->tier);
        memcpy(release->installed_version, job->identity.version,
               sizeof(release->installed_version));
        memcpy(release->installed_commit, job->identity.commit, sizeof(release->installed_commit));
    } else {
        *release = (ps_app_self_update_release){0};
    }
    free(job);
    *check = NULL;
    return error;
}

void ps_app_self_update_invalidate(ps_app_self_update_check *check) {
    if (check) {
        check->error = PS_ERR_STALE;
    }
}

void ps_app_self_update_cancel(ps_app_self_update_check **check) {
    if (check && *check) {
        ps_app_self_update_check *job = *check;
        close_output(job);
        if (!job->killed)
            kill(job->pid, SIGKILL);
        while (waitpid(job->pid, NULL, 0) < 0 && errno == EINTR) {
        }
        free(job);
        *check = NULL;
    }
}
