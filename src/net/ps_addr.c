/* Purpose: Validates IPv4/IPv6 address literals with optional CIDR prefix bounds.
 * Ownership: Caller owns the input string; no ownership is retained.
 * Threading: Pure and reentrant; no shared state or locks.
 * Lifetime: Uses only stack-local buffers; zero heap or static state.
 * Related: net/ps_addr.h, tests/test_http.c
 */
#include "net/ps_addr.h"

#include <arpa/inet.h>
#include <stddef.h>
#include <string.h>

bool ps_addr_literal_valid(const char *text, bool allow_prefix) {
    char host[64];
    unsigned char address[16];
    const char *prefix;
    if (!text || !text[0])
        return false;
    prefix = strchr(text, '/');
    if (prefix) {
        if (!allow_prefix || prefix == text || prefix[1] == '\0')
            return false;
        size_t length = (size_t)(prefix - text);
        if (length >= sizeof(host))
            return false;
        memcpy(host, text, length);
        host[length] = '\0';
        text = host;
    }
    bool ipv4 = inet_pton(AF_INET, text, address) == 1;
    if (!ipv4 && inet_pton(AF_INET6, text, address) != 1)
        return false;
    if (!prefix)
        return true;
    unsigned bits = 0;
    for (++prefix; *prefix; prefix++) {
        if (*prefix < '0' || *prefix > '9')
            return false;
        bits = bits * 10u + (unsigned)(*prefix - '0');
        if (bits > (ipv4 ? 32u : 128u))
            return false;
    }
    return true;
}
