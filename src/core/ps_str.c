#include "core/ps_str.h"

#include <string.h>

bool ps_copy_text(char *dst, size_t cap, const char *src) {
    if (!dst || !cap)
        return false;
    if (!src)
        src = "";
    size_t length = 0;
    while (length < cap && src[length])
        length++;
    bool fits = length < cap;
    if (!fits)
        length = cap - 1;
    memmove(dst, src, length);
    dst[length] = '\0';
    return fits;
}

char ps_lower_ascii(char value) {
    return value >= 'A' && value <= 'Z' ? (char)(value - 'A' + 'a') : value;
}

bool ps_contains_ci(const char *text, const char *needle) {
    if (!needle || !*needle)
        return true;
    if (!text)
        return false;
    for (; *text; text++) {
        size_t offset = 0;
        while (needle[offset] && text[offset] &&
               ps_lower_ascii(text[offset]) == ps_lower_ascii(needle[offset]))
            offset++;
        if (!needle[offset])
            return true;
    }
    return false;
}

static bool ascii_space(char value) {
    return value == ' ' || (value >= '\t' && value <= '\r');
}

char *ps_trim(char *text) {
    if (!text)
        return NULL;
    while (ascii_space(*text))
        text++;
    size_t length = strlen(text);
    while (length && ascii_space(text[length - 1]))
        length--;
    text[length] = '\0';
    return text;
}

int32_t ps_clamp_percent(int32_t value) {
    if (value < 0)
        return 0;
    return value > 100 ? 100 : value;
}

bool ps_str_append(char *dst, size_t cap, const char *src) {
    if (!dst || !src)
        return false;
    size_t used = 0;
    while (used < cap && dst[used])
        used++;
    if (used == cap)
        return false;
    size_t length = strlen(src);
    if (length >= cap - used)
        return false;
    memmove(dst + used, src, length + 1);
    return true;
}
