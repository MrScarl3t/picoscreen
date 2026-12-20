#include "net/ps_net_socket.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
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

ps_err_t ps_net_socket_connect(const ps_url *url, int *out_fd) {
    struct sockaddr_storage storage;
    socklen_t storage_length = fill_address(url, &storage);
    int fd;
    int flags;
    int result;
    if (storage_length == 0) {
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
    result = connect(fd, (struct sockaddr *)&storage, storage_length);
    if (result != 0 && errno != EINPROGRESS && errno != EAGAIN && errno != EINTR) {
        close(fd);
        return PS_ERR_IO;
    }
    *out_fd = fd;
    return result == 0 ? PS_OK : PS_ERR_INCOMPLETE;
}
