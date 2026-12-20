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
#include "net/ps_net_socket.h"
#include "net/ps_ws_internal.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

ps_err_t ps_ws_connect_start(const ps_url *url, int *out_fd) {
    if (url == NULL || out_fd == NULL) {
        return PS_ERR_INVALID;
    }
    if (url->tls) {
        return PS_ERR_UNSUPPORTED;
    }
    return ps_net_socket_connect(url, out_fd);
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
