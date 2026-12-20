/* Purpose: Open a nonblocking IPv4 or IPv6 TCP socket. */
/* Ownership: Caller owns returned descriptor on success or incomplete. */
/* Threading: Reentrant across independent socket owners. */
/* Lifetime: No retained resources; caller closes descriptor. */
/* Related: net/ps_http_connect.c and net/ps_ws_connect.c. */
#ifndef PS_NET_SOCKET_H
#define PS_NET_SOCKET_H

#include "net/ps_url.h"

ps_err_t ps_net_socket_connect(const ps_url *url, int *out_fd);

#endif
