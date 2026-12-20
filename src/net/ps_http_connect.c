#include "net/ps_http_internal.h"
#include "net/ps_net_socket.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <netinet/in.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "core/ps_time.h"

int64_t ps_http_deadline_after(int64_t now, uint32_t timeout_ms, int64_t total_deadline) {
    int64_t value = now + (int64_t)timeout_ms;
    return value < total_deadline ? value : total_deadline;
}

int ps_http_poll_ready(int fd, short events, int64_t deadline) {
    for (;;) {
        struct pollfd item;
        int timeout;
        int64_t now = ps_now_ms();
        int result;
        if (now < 0) {
            return -1;
        }
        if (now >= deadline) {
            return 0;
        }
        timeout = deadline - now > (int64_t)INT_MAX ? INT_MAX : (int)(deadline - now);
        item.fd = fd;
        item.events = events;
        item.revents = 0;
        result = poll(&item, 1, timeout);
        if (result > 0) {
            if ((item.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0 &&
                (item.revents & events) == 0) {
                return -1;
            }
            return 1;
        }
        if (result == 0) {
            return 0;
        }
        if (errno != EINTR) {
            return -1;
        }
    }
}

ps_err_t ps_http_open_socket(const ps_url *url, int *out_fd) {
    ps_err_t status = ps_net_socket_connect(url, out_fd);
    return status == PS_ERR_INCOMPLETE ? PS_OK : status;
}

ps_err_t ps_http_finish_connect(int fd) {
    int socket_error = 0;
    socklen_t error_length = sizeof(socket_error);
    if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &socket_error, &error_length) != 0 ||
        socket_error != 0) {
        return socket_error == ETIMEDOUT ? PS_ERR_TIMEOUT : PS_ERR_IO;
    }
    return PS_OK;
}

ps_err_t ps_http_connect(const ps_url *url, const ps_http_timeouts *timeouts,
                         int64_t total_deadline, int *out_fd, ps_tls_conn *tls) {
    int fd = -1;
    int result;
    ps_err_t status;
    if (url == NULL || out_fd == NULL || (url->tls && tls == NULL)) {
        return PS_ERR_INVALID;
    }
    if (url->tls && !ps_tls_available()) {
        return PS_ERR_UNSUPPORTED;
    }
    status = ps_http_open_socket(url, &fd);
    if (status != PS_OK) {
        return status;
    }
    result = ps_http_poll_ready(
        fd, POLLOUT, ps_http_deadline_after(ps_now_ms(), timeouts->connect_ms, total_deadline));
    if (result == 0) {
        close(fd);
        return PS_ERR_TIMEOUT;
    }
    if (result < 0) {
        close(fd);
        return PS_ERR_IO;
    }
    status = ps_http_finish_connect(fd);
    if (status != PS_OK) {
        close(fd);
        return status;
    }
    if (url->tls) {
        status = ps_tls_connect(tls, fd, url->host, total_deadline);
        if (status != PS_OK) {
            close(fd);
            return status;
        }
    }
    *out_fd = fd;
    return PS_OK;
}
