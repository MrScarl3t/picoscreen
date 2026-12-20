/*
 * Purpose: Computes RFC 6455 Sec-WebSocket-Accept values (SHA-1 plus base64).
 * Ownership: Pure functions; writes only the caller's output buffer.
 * Threading: Reentrant; no global state.
 * Lifetime: Fixed stack buffers; no allocation.
 * Related: net/ps_ws_handshake.c, net/ps_ws.h.
 */
#include "net/ps_ws.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define PS_WS_GUID "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"

typedef struct sha1_ctx {
    uint32_t h[5];
    uint64_t length;
    uint8_t block[64];
    size_t used;
} sha1_ctx;

static uint32_t rol32(uint32_t value, unsigned bits) {
    return (value << bits) | (value >> (32u - bits));
}

static void sha1_block(sha1_ctx *ctx, const uint8_t *block) {
    uint32_t w[80];
    uint32_t a;
    uint32_t b;
    uint32_t c;
    uint32_t d;
    uint32_t e;
    size_t index;
    for (index = 0; index < 16; index++) {
        w[index] = ((uint32_t)block[index * 4] << 24) | ((uint32_t)block[index * 4 + 1] << 16) |
                   ((uint32_t)block[index * 4 + 2] << 8) | (uint32_t)block[index * 4 + 3];
    }
    for (index = 16; index < 80; index++) {
        w[index] = rol32(w[index - 3] ^ w[index - 8] ^ w[index - 14] ^ w[index - 16], 1);
    }
    a = ctx->h[0];
    b = ctx->h[1];
    c = ctx->h[2];
    d = ctx->h[3];
    e = ctx->h[4];
    for (index = 0; index < 80; index++) {
        uint32_t f;
        uint32_t k;
        uint32_t temp;
        if (index < 20) {
            f = (b & c) | ((~b) & d);
            k = 0x5A827999u;
        } else if (index < 40) {
            f = b ^ c ^ d;
            k = 0x6ED9EBA1u;
        } else if (index < 60) {
            f = (b & c) | (b & d) | (c & d);
            k = 0x8F1BBCDCu;
        } else {
            f = b ^ c ^ d;
            k = 0xCA62C1D6u;
        }
        temp = rol32(a, 5) + f + e + k + w[index];
        e = d;
        d = c;
        c = rol32(b, 30);
        b = a;
        a = temp;
    }
    ctx->h[0] += a;
    ctx->h[1] += b;
    ctx->h[2] += c;
    ctx->h[3] += d;
    ctx->h[4] += e;
}

static void sha1_init(sha1_ctx *ctx) {
    ctx->h[0] = 0x67452301u;
    ctx->h[1] = 0xEFCDAB89u;
    ctx->h[2] = 0x98BADCFEu;
    ctx->h[3] = 0x10325476u;
    ctx->h[4] = 0xC3D2E1F0u;
    ctx->length = 0;
    ctx->used = 0;
}

static void sha1_update(sha1_ctx *ctx, const uint8_t *data, size_t length) {
    ctx->length += (uint64_t)length * 8u;
    while (length > 0) {
        size_t space = sizeof(ctx->block) - ctx->used;
        size_t take = length < space ? length : space;
        memcpy(ctx->block + ctx->used, data, take);
        ctx->used += take;
        data += take;
        length -= take;
        if (ctx->used == sizeof(ctx->block)) {
            sha1_block(ctx, ctx->block);
            ctx->used = 0;
        }
    }
}

static void sha1_final(sha1_ctx *ctx, uint8_t digest[20]) {
    uint8_t pad[72];
    uint64_t bits = ctx->length;
    size_t index;
    memset(pad, 0, sizeof(pad));
    pad[0] = 0x80u;
    {
        size_t pad_length = ctx->used < 56u ? 56u - ctx->used : 120u - ctx->used;
        sha1_update(ctx, pad, pad_length);
    }
    for (index = 0; index < 8; index++) {
        pad[index] = (uint8_t)(bits >> (56u - 8u * index));
    }
    sha1_update(ctx, pad, 8);
    for (index = 0; index < 5; index++) {
        digest[index * 4] = (uint8_t)(ctx->h[index] >> 24);
        digest[index * 4 + 1] = (uint8_t)(ctx->h[index] >> 16);
        digest[index * 4 + 2] = (uint8_t)(ctx->h[index] >> 8);
        digest[index * 4 + 3] = (uint8_t)ctx->h[index];
    }
}

void ps_ws_base64_encode(const uint8_t *input, size_t length, char *out, size_t capacity) {
    static const char ALPHABET[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t in = 0;
    size_t used = 0;
    if (out == NULL || capacity == 0 || (input == NULL && length > 0)) {
        return;
    }
    while (in < length && used + 4 < capacity) {
        uint32_t value = (uint32_t)input[in] << 16;
        size_t remain = length - in;
        if (remain > 1) {
            value |= (uint32_t)input[in + 1] << 8;
        }
        if (remain > 2) {
            value |= input[in + 2];
        }
        out[used++] = ALPHABET[(value >> 18) & 0x3Fu];
        out[used++] = ALPHABET[(value >> 12) & 0x3Fu];
        out[used++] = remain > 1 ? ALPHABET[(value >> 6) & 0x3Fu] : '=';
        out[used++] = remain > 2 ? ALPHABET[value & 0x3Fu] : '=';
        in += remain > 3 ? 3 : remain;
    }
    out[used] = '\0';
}

ps_err_t ps_ws_accept_key(const char *key, char *out, size_t capacity) {
    sha1_ctx context;
    uint8_t digest[20];
    char joined[64];
    if (key == NULL || out == NULL || capacity < 29 || strlen(key) + strlen(PS_WS_GUID) >= 64) {
        return PS_ERR_INVALID;
    }
    snprintf(joined, sizeof(joined), "%s%s", key, PS_WS_GUID);
    sha1_init(&context);
    sha1_update(&context, (const uint8_t *)joined, strlen(joined));
    sha1_final(&context, digest);
    ps_ws_base64_encode(digest, sizeof(digest), out, capacity);
    return PS_OK;
}

static char lower_char(char value) {
    return value >= 'A' && value <= 'Z' ? (char)(value - 'A' + 'a') : value;
}

static bool equals_ci(const char *left, const char *right, size_t length) {
    size_t index;
    for (index = 0; index < length; index++) {
        if (lower_char(left[index]) != lower_char(right[index])) {
            return false;
        }
    }
    return true;
}

static const char *find_header(const char *headers, const char *name) {
    size_t name_length = strlen(name);
    const char *line = headers;
    while (line != NULL && *line != '\0') {
        size_t index;
        bool match = true;
        for (index = 0; index < name_length; index++) {
            if (line[index] == '\0' || lower_char(line[index]) != lower_char(name[index])) {
                match = false;
                break;
            }
        }
        if (match && line[name_length] == ':') {
            const char *value = line + name_length + 1;
            while (*value == ' ' || *value == '\t') {
                value++;
            }
            return value;
        }
        line = strstr(line, "\r\n");
        if (line != NULL) {
            line += 2;
        }
    }
    return NULL;
}

static bool value_has_token(const char *value, const char *token) {
    size_t token_length = strlen(token);
    size_t length;
    if (value == NULL) {
        return false;
    }
    length = strcspn(value, "\r\n");
    while (length > 0) {
        size_t item = 0;
        size_t start;
        while (item < length && (value[item] == ' ' || value[item] == '\t')) {
            item++;
        }
        start = item;
        while (item < length && value[item] != ',') {
            item++;
        }
        while (item > start && (value[item - 1] == ' ' || value[item - 1] == '\t')) {
            item--;
        }
        if (item - start == token_length && equals_ci(value + start, token, token_length)) {
            return true;
        }
        if (item >= length) {
            break;
        }
        value += item + 1;
        length -= item + 1;
    }
    return false;
}

static bool header_equals(const char *headers, const char *name, const char *expected) {
    const char *value = find_header(headers, name);
    size_t length;
    if (value == NULL) {
        return false;
    }
    length = strcspn(value, "\r\n");
    while (length > 0 && (value[length - 1] == ' ' || value[length - 1] == '\t'))
        length--;
    return length == strlen(expected) && strncmp(value, expected, length) == 0;
}

ps_err_t ps_ws_validate_upgrade(const char *headers, const char *key) {
    char accept[PS_WS_ACCEPT_MAX];
    if (headers == NULL || key == NULL) {
        return PS_ERR_INVALID;
    }
    if (strncmp(headers, "HTTP/1.1 101", 12) != 0 || (headers[12] != '\r' && headers[12] != ' ')) {
        return PS_ERR_HTTP;
    }
    if (!value_has_token(find_header(headers, "Upgrade"), "websocket") ||
        !value_has_token(find_header(headers, "Connection"), "upgrade")) {
        return PS_ERR_PROTOCOL;
    }
    if (ps_ws_accept_key(key, accept, sizeof(accept)) != PS_OK ||
        !header_equals(headers, "Sec-WebSocket-Accept", accept)) {
        return PS_ERR_PROTOCOL;
    }
    return PS_OK;
}
