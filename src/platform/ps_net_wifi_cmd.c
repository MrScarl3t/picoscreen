/* Purpose: Bounded no-shell fork/execv command helpers for wpa_cli/ip tools.
 * Ownership: Callers own output buffers; this module owns no heap state.
 * Threading: Bounded calls from a single Wi-Fi worker; children always reaped.
 * Lifetime: All buffers are stack-local; tool paths are copied into caller storage.
 * Related: ps_net_wifi_int.h, ps_net_wifi.c, ps_net_wifi_parse.c
 */
#include "platform/ps_net_wifi_int.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static const char *const s_wpa_paths[] = {"/usr/sbin/wpa_cli", "/sbin/wpa_cli", "/usr/bin/wpa_cli",
                                          "/bin/wpa_cli"};
static const char *const s_ip_paths[] = {"/sbin/ip", "/usr/sbin/ip", "/usr/bin/ip", "/bin/ip"};

void ps_wifi_copy_str(char *dst, size_t cap, const char *src) {
    size_t i = 0;
    if (!dst || cap == 0)
        return;
    if (!src)
        src = "";
    while (src[i] && i + 1 < cap) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

void ps_wifi_copy_line(char *dst, size_t cap, const char *src, size_t len) {
    size_t i = 0;
    if (!dst || cap == 0)
        return;
    while (i < len && src[i] && i + 1 < cap) {
        unsigned char c = (unsigned char)src[i];
        dst[i] = (c < 0x20 || c == 0x7f) ? ' ' : (char)c;
        i++;
    }
    while (i > 0 && dst[i - 1] == ' ')
        i--;
    dst[i] = '\0';
}

void ps_wifi_set_notice(char *notice, size_t cap, const char *text) {
    if (!notice || cap == 0)
        return;
    ps_wifi_copy_str(notice, cap, text);
}

int64_t ps_wifi_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

void ps_wifi_sleep_ms(int ms) {
    struct timespec ts;
    if (ms <= 0)
        return;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    while (nanosleep(&ts, &ts) < 0 && errno == EINTR) {
    }
}

static bool find_tool(const char *const *paths, size_t count, const char *name, char *out,
                      size_t cap) {
    for (size_t i = 0; i < count; i++) {
        if (access(paths[i], X_OK) == 0) {
            ps_wifi_copy_str(out, cap, paths[i]);
            return true;
        }
    }
    const char *path = getenv("PATH");
    char candidate[WIFI_TOOL_PATH_MAX];
    if (!path || !path[0])
        return false;
    while (*path) {
        const char *end = strchr(path, ':');
        size_t len = end ? (size_t)(end - path) : strlen(path);
        if (len > 0 && len < sizeof(candidate) - 1) {
            int n = snprintf(candidate, sizeof(candidate), "%.*s/%s", (int)len, path, name);
            if (n > 0 && (size_t)n < sizeof(candidate) && access(candidate, X_OK) == 0) {
                ps_wifi_copy_str(out, cap, candidate);
                return true;
            }
        }
        if (!end)
            break;
        path = end + 1;
    }
    return false;
}

/* Runs argv[0] directly (no shell), captures merged stdout/stderr into out.
 * Returns exit status, 127 for spawn/exec failure, or -1 on timeout/setup error. */
int ps_wifi_run_cmd(const char *tool, char *const argv[], char *out, size_t out_cap,
                    int timeout_ms) {
    if (out && out_cap)
        out[0] = '\0';
    if (!tool || !argv || !argv[0] || timeout_ms <= 0)
        return -1;
    int fds[2];
    if (pipe(fds) != 0)
        return -1;
    int flags = fcntl(fds[0], F_GETFL, 0);
    if (flags >= 0)
        (void)fcntl(fds[0], F_SETFL, flags | O_NONBLOCK);
    (void)fcntl(fds[0], F_SETFD, FD_CLOEXEC);
    (void)fcntl(fds[1], F_SETFD, FD_CLOEXEC);
    pid_t pid = fork();
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        return -1;
    }
    if (pid == 0) {
        int devnull = open("/dev/null", O_RDONLY);
        if (devnull >= 0) {
            (void)dup2(devnull, STDIN_FILENO);
            if (devnull > 2)
                close(devnull);
        }
        (void)dup2(fds[1], STDOUT_FILENO);
        (void)dup2(fds[1], STDERR_FILENO);
        if (fds[1] > 2)
            close(fds[1]);
        close(fds[0]);
        char *const env[] = {"PATH=/usr/bin:/bin:/usr/sbin:/sbin", "LC_ALL=C", NULL};
        execve(tool, argv, env);
        _exit(127);
    }
    close(fds[1]);
    int64_t deadline = ps_wifi_now_ms() + timeout_ms;
    size_t used = 0;
    bool timed_out = false;
    for (;;) {
        int64_t remaining = deadline - ps_wifi_now_ms();
        if (remaining <= 0) {
            timed_out = true;
            break;
        }
        struct pollfd pfd;
        pfd.fd = fds[0];
        pfd.events = POLLIN;
        pfd.revents = 0;
        int pr = poll(&pfd, 1, (int)remaining);
        if (pr < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        if (pr == 0) {
            timed_out = true;
            break;
        }
        char buf[256];
        ssize_t n = read(fds[0], buf, sizeof(buf));
        if (n > 0) {
            if (out && out_cap > 1 && used < out_cap - 1) {
                size_t take = (size_t)n;
                if (take > out_cap - 1 - used)
                    take = out_cap - 1 - used;
                memcpy(out + used, buf, take);
                used += take;
                out[used] = '\0';
            }
            continue;
        }
        if (n == 0)
            break;
        if (errno == EINTR)
            continue;
        if (errno != EAGAIN && errno != EWOULDBLOCK)
            break;
        if (pfd.revents & (POLLHUP | POLLERR | POLLNVAL))
            break;
    }
    close(fds[0]);
    if (timed_out) {
        (void)kill(pid, SIGKILL);
        int status = 0;
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
        }
        return -1;
    }
    int status = 0;
    for (;;) {
        pid_t w = waitpid(pid, &status, WNOHANG);
        if (w == pid)
            break;
        if (w < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (ps_wifi_now_ms() >= deadline) {
            (void)kill(pid, SIGKILL);
            while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
            }
            return -1;
        }
        ps_wifi_sleep_ms(5);
    }
    if (WIFEXITED(status))
        return WEXITSTATUS(status);
    return -1;
}

void ps_wifi_iface(char *out, size_t cap) {
    const char *env;
    size_t i = 0;
    if (!out || cap == 0)
        return;
    env = getenv("PS_NET_IFACE");
    if (!env || !env[0])
        env = "wlan0";
    for (; env[i] && i + 1 < cap; i++) {
        char c = env[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            c == '_' || c == '-' || c == '.')
            out[i] = c;
        else
            out[i] = '_';
    }
    out[i] = '\0';
    if (!out[0] && cap >= sizeof("wlan0"))
        ps_wifi_copy_str(out, cap, "wlan0");
}

bool ps_wifi_build_wpa_tool(char *out, size_t cap) {
    return find_tool(s_wpa_paths, sizeof(s_wpa_paths) / sizeof(s_wpa_paths[0]), "wpa_cli", out,
                     cap);
}

bool ps_wifi_build_ip_tool(char *out, size_t cap) {
    return find_tool(s_ip_paths, sizeof(s_ip_paths) / sizeof(s_ip_paths[0]), "ip", out, cap);
}

int ps_wifi_wpa_run(const char *tool, const char *iface, const char *const *args, size_t nargs,
                    char *out, size_t cap, int timeout_ms) {
    char *argv[12];
    size_t n = 0;
    if (nargs > 8)
        return -1;
    argv[n++] = (char *)tool;
    argv[n++] = (char *)"-i";
    argv[n++] = (char *)iface;
    for (size_t i = 0; i < nargs; i++)
        argv[n++] = (char *)args[i];
    argv[n] = NULL;
    return ps_wifi_run_cmd(tool, argv, out, cap, timeout_ms);
}

static bool wpa_ok_output(const char *out) {
    return out && strstr(out, "OK") != NULL && strstr(out, "FAIL") == NULL;
}

bool ps_wifi_wpa_ok_call(const char *tool, const char *iface, const char *const *args, size_t nargs,
                         char *out, size_t cap) {
    int rc = ps_wifi_wpa_run(tool, iface, args, nargs, out, cap, WIFI_CMD_TIMEOUT_MS);
    return rc == 0 && wpa_ok_output(out);
}
