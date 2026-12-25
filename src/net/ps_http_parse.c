#include "net/ps_http_internal.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static bool contains_ci(const char *text, size_t length, const char *needle) {
    size_t needle_length = strlen(needle);
    while (length > 0) {
        size_t item = 0;
        while (item < length && text[item] != ',')
            item++;
        size_t start = 0, end = item;
        while (start < end && (text[start] == ' ' || text[start] == '\t'))
            start++;
        while (end > start && (text[end - 1] == ' ' || text[end - 1] == '\t'))
            end--;
        if (end - start == needle_length && strncasecmp(text + start, needle, needle_length) == 0)
            return true;
        if (item == length)
            break;
        text += item + 1;
        length -= item + 1;
    }
    return false;
}

static const char *find_crlf(const char *start, const char *end) {
    const char *cursor = start;
    while (cursor + 1 < end) {
        if (cursor[0] == '\r' && cursor[1] == '\n') {
            return cursor;
        }
        cursor++;
    }
    return NULL;
}

static char *trim_header(char *text) {
    char *end;
    while (*text == ' ' || *text == '\t') {
        text++;
    }
    end = text + strlen(text);
    while (end > text && (end[-1] == ' ' || end[-1] == '\t')) {
        end--;
    }
    *end = '\0';
    return text;
}

static bool valid_header_name(const char *start, const char *end) {
    if (start == end)
        return false;
    for (const char *p = start; p < end; p++) {
        unsigned char c = (unsigned char)*p;
        if (!(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') && !(c >= '0' && c <= '9') &&
            strchr("!#$%&'*+-.^_`|~", c) == NULL)
            return false;
    }
    return true;
}

ps_err_t ps_http_parse_headers(const char *raw, size_t header_length, ps_http_response *response,
                               bool *chunked, size_t body_limit) {
    const char *cursor = raw;
    const char *end = raw + header_length;
    char line[256];
    bool have_status = false;
    bool terminated = false;
    while (cursor < end) {
        const char *line_end = find_crlf(cursor, end);
        size_t length;
        char *colon;
        char *name;
        char *value;
        if (line_end == NULL) {
            return PS_ERR_PROTOCOL;
        }
        length = (size_t)(line_end - cursor);
        if (memchr(cursor, '\0', length) != NULL) {
            return PS_ERR_PROTOCOL;
        }
        const char *separator = NULL;
        if (have_status && length != 0) {
            separator = memchr(cursor, ':', length);
            if (separator == NULL || !valid_header_name(cursor, separator))
                return PS_ERR_PROTOCOL;
        }
        if (length >= sizeof(line)) {
            if (!have_status || separator == NULL)
                return PS_ERR_PROTOCOL;
            size_t name_length = (size_t)(separator - cursor);
            if ((name_length == 14 && strncasecmp(cursor, "Content-Length", 14) == 0) ||
                (name_length == 17 && strncasecmp(cursor, "Transfer-Encoding", 17) == 0))
                return PS_ERR_PROTOCOL;
            cursor = line_end + 2;
            continue;
        }
        memcpy(line, cursor, length);
        line[length] = '\0';
        cursor = line_end + 2;
        if (!have_status) {
            unsigned int status;
            size_t line_length = strlen(line);
            if (line_length < 12 || strncmp(line, "HTTP/1.", 7) != 0 ||
                (line[7] != '0' && line[7] != '1') || line[8] != ' ' ||
                !isdigit((unsigned char)line[9]) || !isdigit((unsigned char)line[10]) ||
                !isdigit((unsigned char)line[11]) || (line[12] != '\0' && line[12] != ' ')) {
                return PS_ERR_PROTOCOL;
            }
            status = (unsigned int)(line[9] - '0') * 100u + (unsigned int)(line[10] - '0') * 10u +
                     (unsigned int)(line[11] - '0');
            if (status < 100u || status > 599u) {
                return PS_ERR_PROTOCOL;
            }
            response->status = (int)status;
            have_status = true;
            continue;
        }
        if (line[0] == '\0') {
            terminated = true;
            break;
        }
        colon = strchr(line, ':');
        if (colon == NULL) {
            continue;
        }
        *colon = '\0';
        name = line;
        value = trim_header(colon + 1);
        if (strcasecmp(name, "Content-Length") == 0) {
            char *number_end = NULL;
            const char *digit = value;
            if (*digit == '\0')
                return PS_ERR_PROTOCOL;
            while (*digit != '\0') {
                if (!isdigit((unsigned char)*digit))
                    return PS_ERR_PROTOCOL;
                digit++;
            }
            unsigned long parsed = strtoul(value, &number_end, 10);
            if (number_end == value || *number_end != '\0') {
                return PS_ERR_PROTOCOL;
            }
            if (parsed > body_limit) {
                return PS_ERR_TOO_LARGE;
            }
            if (response->has_content_length && response->content_length != (size_t)parsed)
                return PS_ERR_PROTOCOL;
            response->has_content_length = true;
            response->content_length = (size_t)parsed;
        } else if (strcasecmp(name, "Transfer-Encoding") == 0 &&
                   contains_ci(value, strlen(value), "chunked")) {
            *chunked = true;
        } else if (strcasecmp(name, "Content-Type") == 0) {
            snprintf(response->content_type, sizeof(response->content_type), "%s", value);
        }
    }
    if (!have_status || !terminated) {
        return PS_ERR_PROTOCOL;
    }
    if (*chunked) {
        response->has_content_length = false;
        response->content_length = 0;
    }
    return PS_OK;
}

static int hex_digit(char character) {
    if (character >= '0' && character <= '9')
        return character - '0';
    if (character >= 'a' && character <= 'f')
        return character - 'a' + 10;
    if (character >= 'A' && character <= 'F')
        return character - 'A' + 10;
    return -1;
}

static ps_err_t read_chunks(ps_http_chunk_cursor *cursor, const char *body, size_t length,
                            char *output, size_t body_limit, bool prefix) {
    while (cursor->phase != PS_HTTP_CHUNK_DONE && cursor->cursor < length) {
        size_t offset = cursor->cursor;
        if (cursor->phase == PS_HTTP_CHUNK_DATA) {
            if (prefix) {
                size_t bytes = length - offset;
                if (bytes > cursor->chunk_size)
                    bytes = cursor->chunk_size;
                if (bytes > body_limit - cursor->output_length)
                    bytes = body_limit - cursor->output_length;
                memmove(output + cursor->output_length, body + offset, bytes);
                cursor->output_length += bytes;
                cursor->cursor += bytes;
                cursor->chunk_size -= bytes;
                offset += bytes;
                if (cursor->chunk_size)
                    return PS_ERR_INCOMPLETE;
            }
            if (length - offset < 2u || length - offset - 2u < cursor->chunk_size)
                return PS_ERR_INCOMPLETE;
            size_t end = offset + cursor->chunk_size;
            if (body[end] != '\r' || body[end + 1] != '\n')
                return PS_ERR_PROTOCOL;
            if (output != NULL)
                memmove(output + cursor->output_length, body + offset, cursor->chunk_size);
            cursor->output_length += cursor->chunk_size;
            cursor->cursor = end + 2u;
            cursor->chunk_size = 0;
            cursor->has_digit = false;
            cursor->phase = PS_HTTP_CHUNK_SIZE;
            continue;
        }
        char character = body[offset];
        if (character == '\r') {
            if (length - offset < 2)
                return PS_ERR_INCOMPLETE;
            if (body[offset + 1] != '\n')
                return PS_ERR_PROTOCOL;
            cursor->cursor += 2;
            if (cursor->phase == PS_HTTP_CHUNK_TRAILER) {
                if (!cursor->has_trailer_text)
                    cursor->phase = PS_HTTP_CHUNK_DONE;
                cursor->has_trailer_text = false;
            } else {
                if (!cursor->has_digit)
                    return PS_ERR_PROTOCOL;
                if (!prefix && cursor->chunk_size > body_limit - cursor->output_length)
                    return PS_ERR_TOO_LARGE;
                cursor->phase = cursor->chunk_size ? PS_HTTP_CHUNK_DATA : PS_HTTP_CHUNK_TRAILER;
            }
        } else {
            cursor->cursor++;
            if (cursor->phase == PS_HTTP_CHUNK_TRAILER) {
                cursor->has_trailer_text = true;
            } else if (cursor->phase == PS_HTTP_CHUNK_SIZE) {
                if (character == ';') {
                    cursor->phase = PS_HTTP_CHUNK_EXTENSION;
                } else {
                    int digit = hex_digit(character);
                    if (digit < 0)
                        return PS_ERR_PROTOCOL;
                    size_t max_size = prefix ? SIZE_MAX : body_limit;
                    if ((size_t)digit > max_size ||
                        cursor->chunk_size > (max_size - (size_t)digit) / 16u)
                        return PS_ERR_TOO_LARGE;
                    cursor->chunk_size = cursor->chunk_size * 16u + (size_t)digit;
                    cursor->has_digit = true;
                }
            }
        }
    }
    if (cursor->phase != PS_HTTP_CHUNK_DONE)
        return PS_ERR_INCOMPLETE;
    if (output != NULL)
        output[cursor->output_length] = 0;
    return PS_OK;
}

ps_err_t ps_http_read_chunk_prefix(ps_http_chunk_cursor *cursor, char *body, size_t length,
                                   size_t body_limit) {
    return read_chunks(cursor, body, length, body, body_limit, true);
}

ps_err_t ps_http_read_chunks(ps_http_chunk_cursor *cursor, const char *body, size_t length,
                             char *output, size_t body_limit) {
    return read_chunks(cursor, body, length, output, body_limit, false);
}

ps_err_t ps_http_decode_chunked(const char *body, size_t length, ps_http_response *response) {
    ps_http_chunk_cursor cursor = {0};
    ps_err_t result = ps_http_read_chunks(&cursor, body, length, response->body, PS_HTTP_MAX_BODY);
    if (result == PS_OK)
        response->body_length = cursor.output_length;
    return result;
}
