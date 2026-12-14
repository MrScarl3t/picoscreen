/*
 * Purpose: Fetches bounded Moonraker file, metadata, queue, and history results.
 * Ownership: Caller owns fetcher, response-free models, and output buffers.
 * Threading: Blocking poll-deadline calls; one fetcher per owner thread.
 * Lifetime: No heap; responses are stack bounded and copied into models.
 * Related: net/ps_files_net.h, net/ps_files_parse.c, net/ps_http.h.
 */
#include "net/ps_files_net.h"

#include <stdio.h>
#include <string.h>

static void copy_text(char *out, size_t capacity, const char *text) {
    size_t length;
    if (out == NULL || capacity == 0) {
        return;
    }
    out[0] = '\0';
    if (text == NULL) {
        return;
    }
    length = strlen(text);
    if (length >= capacity) {
        length = capacity - 1;
    }
    memcpy(out, text, length);
    out[length] = '\0';
}

bool ps_files_encode(const char *input, char *output, size_t capacity) {
    static const char HEX[] = "0123456789ABCDEF";
    size_t used = 0;
    if (input == NULL || output == NULL || capacity == 0) {
        return false;
    }
    while (*input != '\0') {
        unsigned char character = (unsigned char)*input++;
        bool plain = (character >= 'a' && character <= 'z') ||
                     (character >= 'A' && character <= 'Z') ||
                     (character >= '0' && character <= '9') || character == '-' ||
                     character == '_' || character == '.' || character == '~';
        if (plain) {
            if (used + 1 >= capacity) {
                output[0] = '\0';
                return false;
            }
            output[used++] = (char)character;
        } else {
            if (used + 3 >= capacity) {
                output[0] = '\0';
                return false;
            }
            output[used++] = '%';
            output[used++] = HEX[character >> 4];
            output[used++] = HEX[character & 0x0Fu];
        }
    }
    output[used] = '\0';
    return true;
}

void ps_files_fetcher_init(ps_files_fetcher *fetcher) {
    if (fetcher == NULL) {
        return;
    }
    memset(fetcher, 0, sizeof(*fetcher));
    ps_http_timeouts_default(&fetcher->timeouts);
}

ps_err_t ps_files_fetcher_configure(ps_files_fetcher *fetcher, const char *url, const char *token,
                                    const ps_http_timeouts *timeouts) {
    ps_err_t error;
    if (fetcher == NULL || url == NULL) {
        return PS_ERR_INVALID;
    }
    error = ps_url_parse(url, &fetcher->url);
    if (error != PS_OK) {
        return error;
    }
    copy_text(fetcher->token, sizeof(fetcher->token), token);
    if (timeouts != NULL) {
        fetcher->timeouts = *timeouts;
    }
    return PS_OK;
}

static ps_err_t request(ps_files_fetcher *fetcher, const char *path, ps_http_response *response) {
    ps_err_t error = ps_http_get(&fetcher->url, path, fetcher->token, &fetcher->timeouts, response);
    if (error == PS_ERR_HTTP && (response->status == 401 || response->status == 403)) {
        return PS_ERR_AUTH;
    }
    return error;
}

static ps_err_t module_error(const ps_http_response *response, ps_err_t error) {
    if (error == PS_ERR_HTTP && response->status == 404) {
        return PS_ERR_UNSUPPORTED;
    }
    return error;
}

ps_err_t ps_files_metadata_path(const char *path, char *output, size_t capacity) {
    char encoded[PS_FILE_PATH_MAX * 3];
    int written;
    if (path == NULL || output == NULL || capacity == 0 || !ps_file_path_safe(path)) {
        return PS_ERR_INVALID;
    }
    output[0] = '\0';
    if (!ps_files_encode(path, encoded, sizeof(encoded))) {
        return PS_ERR_TOO_LARGE;
    }
    written = snprintf(output, capacity, "/server/files/metadata?filename=%s", encoded);
    if (written < 0 || (size_t)written >= capacity) {
        output[0] = '\0';
        return PS_ERR_TOO_LARGE;
    }
    return PS_OK;
}

/* Encodes each path segment but keeps '/' separators literal for URL paths. */
static bool encode_segments(const char *input, char *output, size_t capacity) {
    size_t used = 0;
    while (*input != '\0') {
        const char *slash = strchr(input, '/');
        size_t length = slash != NULL ? (size_t)(slash - input) : strlen(input);
        char segment[PS_FILE_PATH_MAX];
        char encoded[PS_FILE_PATH_MAX * 3];
        size_t encoded_length;
        if (length == 0 || length >= sizeof(segment)) {
            return false;
        }
        memcpy(segment, input, length);
        segment[length] = '\0';
        if (!ps_files_encode(segment, encoded, sizeof(encoded))) {
            return false;
        }
        encoded_length = strlen(encoded);
        if (used + encoded_length + (slash != NULL ? 2u : 1u) > capacity) {
            return false;
        }
        memcpy(output + used, encoded, encoded_length);
        used += encoded_length;
        if (slash == NULL) {
            break;
        }
        output[used++] = '/';
        input = slash + 1;
    }
    output[used] = '\0';
    return used > 0;
}

ps_err_t ps_files_thumbnail_path(const char *relative_path, char *output, size_t capacity) {
    char encoded[PS_FILE_THUMB_MAX * 3];
    int written;
    if (relative_path == NULL || output == NULL || capacity == 0 ||
        !ps_file_path_safe(relative_path)) {
        return PS_ERR_INVALID;
    }
    output[0] = '\0';
    if (!encode_segments(relative_path, encoded, sizeof(encoded))) {
        return PS_ERR_TOO_LARGE;
    }
    written = snprintf(output, capacity, "/server/files/gcodes/%s", encoded);
    if (written < 0 || (size_t)written >= capacity) {
        output[0] = '\0';
        return PS_ERR_TOO_LARGE;
    }
    return PS_OK;
}

ps_err_t ps_files_fetch_list(ps_files_fetcher *fetcher, ps_file_list *list) {
    ps_http_response response;
    ps_err_t error;
    if (fetcher == NULL || list == NULL) {
        return PS_ERR_INVALID;
    }
    error = request(fetcher, "/server/files/list?root=gcodes", &response);
    if (error != PS_OK) {
        return error;
    }
    return ps_parse_file_list(response.body, response.body_length, list);
}

ps_err_t ps_files_fetch_metadata(ps_files_fetcher *fetcher, const char *path,
                                 ps_file_entry *entry) {
    ps_http_response response;
    char request_path[PS_HTTP_MAX_PATH];
    ps_err_t error;
    if (fetcher == NULL || entry == NULL) {
        return PS_ERR_INVALID;
    }
    error = ps_files_metadata_path(path, request_path, sizeof(request_path));
    if (error != PS_OK) {
        return error;
    }
    error = request(fetcher, request_path, &response);
    if (error != PS_OK) {
        return error;
    }
    copy_text(entry->path, sizeof(entry->path), path);
    return ps_parse_file_metadata(response.body, response.body_length, entry);
}

ps_err_t ps_files_fetch_queue(ps_files_fetcher *fetcher, ps_job_queue *queue) {
    ps_http_response response;
    ps_err_t error;
    if (fetcher == NULL || queue == NULL) {
        return PS_ERR_INVALID;
    }
    error = request(fetcher, "/server/job_queue/status", &response);
    if (error != PS_OK) {
        queue->available = false;
        return module_error(&response, error);
    }
    return ps_parse_job_queue(response.body, response.body_length, queue);
}

ps_err_t ps_files_fetch_history(ps_files_fetcher *fetcher, uint32_t limit, ps_history *history) {
    ps_http_response response;
    char path[64];
    ps_err_t error;
    if (fetcher == NULL || history == NULL || limit == 0 || limit > 100) {
        return PS_ERR_INVALID;
    }
    snprintf(path, sizeof(path), "/server/history/list?limit=%u", (unsigned)limit);
    error = request(fetcher, path, &response);
    if (error != PS_OK) {
        history->available = false;
        return module_error(&response, error);
    }
    return ps_parse_history(response.body, response.body_length, history);
}

ps_err_t ps_files_fetch_thumbnail(ps_files_fetcher *fetcher, const char *relative_path,
                                  uint8_t *buffer, size_t capacity, size_t *length) {
    ps_http_response response;
    char encoded[PS_FILE_THUMB_MAX * 3];
    char path[PS_HTTP_MAX_PATH];
    ps_err_t error;
    int written;
    if (fetcher == NULL || buffer == NULL || capacity == 0 || length == NULL ||
        !ps_file_path_safe(relative_path)) {
        return PS_ERR_INVALID;
    }
    *length = 0;
    if (!ps_files_encode(relative_path, encoded, sizeof(encoded))) {
        return PS_ERR_TOO_LARGE;
    }
    written = snprintf(path, sizeof(path), "/server/files/gcodes/%s", encoded);
    if (written < 0 || (size_t)written >= sizeof(path)) {
        return PS_ERR_TOO_LARGE;
    }
    error = request(fetcher, path, &response);
    if (error != PS_OK) {
        return error;
    }
    if (response.body_length > capacity) {
        return PS_ERR_TOO_LARGE;
    }
    memcpy(buffer, response.body, response.body_length);
    *length = response.body_length;
    return PS_OK;
}
