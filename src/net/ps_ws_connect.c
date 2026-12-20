/*
 * Purpose: Starts/polls plaintext non-blocking TCP for the WebSocket codec.
 * Ownership: Creates a descriptor on success; the caller owns and closes it.
 * Threading: Non-blocking calls only; one owner drives each descriptor.
 * Lifetime: No allocation; the socket is returned through out_fd.
 * Related: net/ps_ws_internal.h, net/ps_ws_handshake.c.
 *
 * TLS/WSS is intentionally unsupported: ps_url.tls URLs are rejected with
 * PS_ERR_UNSUPPORTED before any socket is created, so an https:// printer URL
 * can never silently downgrade the WebSocket handshake to plaintext.
 */
#include "net/ps_ws_internal.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static socklen_t fill_address(const ps_url *url, struct sockaddr_storage *storage) {
    memset(storage, 0, sizeof(*storage));
    if (strcmp(url->host, "localhost") == 0) {
        struct sockaddr_in *address = (struct sockaddr_in *)storage;
        address->sin_family = AF_INET;
        address->sin_port = htons(url->port);
        address->sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        return (socklen_t)sizeof(*address);
    }
    {
        struct in_addr address4;
        if (inet_pton(AF_INET, url->host, &address4) == 1) {
            struct sockaddr_in *address = (struct sockaddr_in *)storage;
            address->sin_family = AF_INET;
            address->sin_port = htons(url->port);
            address->sin_addr = address4;
            return (socklen_t)sizeof(*address);
        }
    }
    {
        struct in6_addr address6;
        if (inet_pton(AF_INET6, url->host, &address6) == 1) {
            struct sockaddr_in6 *address = (struct sockaddr_in6 *)storage;
            address->sin6_family = AF_INET6;
            address->sin6_port = htons(url->port);
            address->sin6_addr = address6;
            return (socklen_t)sizeof(*address);
        }
    }
    return 0;
}

ps_err_t ps_ws_connect_start(const ps_url *url, int *out_fd) {
    struct sockaddr_storage storage;
    socklen_t length;
    int fd;
    int flags;
    int result;
    if (url == NULL || out_fd == NULL) {
        return PS_ERR_INVALID;
    }
    if (url->tls) {
        return PS_ERR_UNSUPPORTED;
    }
    length = fill_address(url, &storage);
    if (length == 0) {
        return PS_ERR_UNSUPPORTED;
    }
    fd = socket(((struct sockaddr *)&storage)->sa_family, SOCK_STREAM, 0);
    if (fd < 0) {
        return PS_ERR_IO;
    }
    flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) {
        close(fd);
        return PS_ERR_IO;
    }
    (void)fcntl(fd, F_SETFD, FD_CLOEXEC);
    result = connect(fd, (struct sockaddr *)&storage, length);
    if (result == 0) {
        *out_fd = fd;
        return PS_OK;
    }
    if (errno == EINPROGRESS || errno == EAGAIN || errno == EINTR) {
        *out_fd = fd;
        return PS_ERR_INCOMPLETE;
    }
    close(fd);
    return PS_ERR_IO;
}

ps_err_t ps_ws_connect_poll(int fd) {
    struct pollfd item;
    int result;
    int socket_error = 0;
    socklen_t error_length = sizeof(socket_error);
    if (fd < 0) {
        return PS_ERR_INVALID;
    }
    item.fd = fd;
    item.events = POLLOUT;
    item.revents = 0;
    result = poll(&item, 1, 0);
    if (result == 0) {
        return PS_ERR_INCOMPLETE;
    }
    if (result < 0) {
        return errno == EINTR ? PS_ERR_INCOMPLETE : PS_ERR_IO;
    }
    if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &socket_error, &error_length) != 0) {
        return PS_ERR_IO;
    }
    return socket_error == 0 ? PS_OK : PS_ERR_IO;
}
