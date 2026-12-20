#include "net/ps_http.h"
#include "ps_build_config.h"
#include <stdio.h>
#include <string.h>

void ps_http_timeouts_default(ps_http_timeouts *timeouts) {
    if (timeouts != NULL) {
        timeouts->connect_ms = 2000;
        timeouts->write_ms = 2000;
        timeouts->read_ms = 3000;
        timeouts->total_ms = 6000;
    }
}

void ps_http_response_reset(ps_http_response *response) {
    if (response == NULL) {
        return;
    }
    response->status = 0;
    response->has_content_length = false;
    response->content_length = 0;
    response->body_length = 0;
    response->content_type[0] = '\0';
    response->body[0] = '\0';
}

bool ps_http_safe_text(const char *text, size_t capacity) {
    size_t length;
    if (text == NULL) {
        return true;
    }
    length = strlen(text);
    if (length >= capacity) {
        return false;
    }
    for (size_t i = 0; i < length; i++) {
        unsigned char c = (unsigned char)text[i];
        if (c <= ' ' || c == 127u)
            return false;
    }
    return true;
}

bool ps_http_token_valid(const char *token, size_t capacity) {
    if (token == NULL) {
        return true;
    }
    if (capacity == 0) {
        return false;
    }
    return ps_http_safe_text(token, capacity);
}

ps_err_t ps_http_build_request(const ps_url *url, const char *path, const char *token,
                               char *request, size_t capacity, size_t *length) {
    char host[PS_URL_HOST_MAX + 16];
    int written;
    const char *auth = "";
    if (!ps_http_token_valid(token, PS_HTTP_MAX_TOKEN)) {
        return PS_ERR_INVALID;
    }
    if (!ps_url_format_host(url, host, sizeof(host))) {
        return PS_ERR_TOO_LARGE;
    }
    if (token != NULL && token[0] != '\0') {
        auth = token;
    }
    if (auth[0] != '\0') {
        written = snprintf(request, capacity,
                           "GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: picoscreen/%s\r\n"
                           "Accept: application/json\r\nAuthorization: Bearer %s\r\n"
                           "Connection: close\r\n\r\n",
                           path, host, PS_VERSION, auth);
    } else {
        written = snprintf(request, capacity,
                           "GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: picoscreen/%s\r\n"
                           "Accept: application/json\r\nConnection: close\r\n\r\n",
                           path, host, PS_VERSION);
    }
    if (written < 0 || (size_t)written >= capacity) {
        return PS_ERR_TOO_LARGE;
    }
    *length = (size_t)written;
    return PS_OK;
}
