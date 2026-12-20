#include "net/ps_url.h"

#include <arpa/inet.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>

#include "ps_build_config.h"

static bool valid_port(const char *text, const char *end, uint16_t *port) {
    unsigned long value = 0;
    size_t digits = 0;
    while (text < end) {
        if (!isdigit((unsigned char)*text)) {
            return false;
        }
        value = value * 10u + (unsigned long)(*text - '0');
        if (value > 65535u) {
            return false;
        }
        digits++;
        text++;
    }
    if (digits == 0 || value == 0) {
        return false;
    }
    *port = (uint16_t)value;
    return true;
}

bool ps_url_supported_host(const char *host) {
    struct in_addr address;
    struct in6_addr address6;
    if (host == NULL || host[0] == '\0') {
        return false;
    }
    if (strcmp(host, "localhost") == 0) {
        return true;
    }
    return inet_pton(AF_INET, host, &address) == 1 || inet_pton(AF_INET6, host, &address6) == 1;
}

ps_err_t ps_url_parse(const char *text, ps_url *url) {
    const char *cursor;
    const char *host_start;
    const char *host_end;
    size_t length;
    uint16_t port = 80;
    bool tls = false;
    if (text == NULL || url == NULL) {
        return PS_ERR_INVALID;
    }
    memset(url, 0, sizeof(*url));
    if (strncmp(text, "http://", 7) == 0) {
        cursor = text + 7;
    } else if (strncmp(text, "https://", 8) == 0 && PS_TIER_ALLOWS_TLS) {
        tls = true;
        port = 443;
        cursor = text + 8;
    } else {
        return PS_ERR_UNSUPPORTED;
    }
    host_start = cursor;
    if (*host_start == '[') {
        host_start++;
        host_end = strchr(host_start, ']');
        if (host_end == NULL) {
            return PS_ERR_INVALID;
        }
        cursor = host_end + 1;
    } else {
        host_end = strpbrk(host_start, ":/?#");
        if (host_end == NULL) {
            host_end = host_start + strlen(host_start);
        }
        cursor = host_end;
    }
    length = (size_t)(host_end - host_start);
    if (length == 0 || length >= PS_URL_HOST_MAX) {
        return PS_ERR_INVALID;
    }
    memcpy(url->host, host_start, length);
    url->host[length] = '\0';
    if (*cursor == ':') {
        const char *port_start = cursor + 1;
        const char *port_end = port_start;
        while (isdigit((unsigned char)*port_end)) {
            port_end++;
        }
        if (!valid_port(port_start, port_end, &port) || (*port_end != '\0' && *port_end != '/')) {
            return PS_ERR_INVALID;
        }
        cursor = port_end;
    }
    if (*cursor != '\0' && *cursor != '/') {
        return PS_ERR_INVALID;
    }
    if (*cursor == '/') {
        cursor++;
        if (*cursor != '\0') {
            return PS_ERR_UNSUPPORTED;
        }
    }
    if (!ps_url_supported_host(url->host)) {
        return PS_ERR_UNSUPPORTED;
    }
    url->port = port;
    url->tls = tls;
    return PS_OK;
}

bool ps_url_format_host(const ps_url *url, char *out, size_t capacity) {
    uint16_t default_port = url->tls ? 443u : 80u;
    bool ipv6 = strchr(url->host, ':') != NULL;
    int written;
    if (url->port == default_port) {
        written = snprintf(out, capacity, ipv6 ? "[%s]" : "%s", url->host);
    } else {
        written =
            snprintf(out, capacity, ipv6 ? "[%s]:%u" : "%s:%u", url->host, (unsigned)url->port);
    }
    return written >= 0 && (size_t)written < capacity;
}
