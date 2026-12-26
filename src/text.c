#include "text.h"

#include <string.h>

#include "spisor/allocation.h"

#define DELETE_CHARACTER 0x7f

const cJSON *member(const cJSON *object, const char *name) {
    return cJSON_GetObjectItemCaseSensitive(object, name);
}

const char *json_text(const cJSON *object, const char *name) {
    return cJSON_GetStringValue(member(object, name));
}

int is_blank(const char *text) {
    return text == NULL || text[strspn(text, " \t\n\v\f\r")] == '\0';
}

const char *filled_text(const char *text) {
    return text == NULL || text[0] == '\0' ? NULL : text;
}

int holds_text(const cJSON *list, const char *text) {
    const cJSON *held;
    cJSON_ArrayForEach(held, list) {
        if (cJSON_IsString(held) && strcmp(held->valuestring, text) == 0) {
            return 1;
        }
    }
    return 0;
}

int add_text_to(cJSON *list, const char *text) {
    cJSON *item = text == NULL ? NULL : cJSON_CreateString(text);
    if (item != NULL && cJSON_AddItemToArray(list, item)) {
        return 1;
    }
    cJSON_Delete(item);
    return 0;
}

int add_optional_text(cJSON *object, const char *name, const char *text) {
    return (text == NULL ? cJSON_AddNullToObject(object, name) : cJSON_AddStringToObject(object, name, text)) != NULL;
}

char *joined_text(const char *const *parts, size_t count) {
    size_t length = 0;
    for (size_t index = 0; index < count; index++) {
        length += strlen(parts[index]);
    }
    char *joined = spisor_memory_allocate(length + 1);
    char *end = joined;
    for (size_t index = 0; joined != NULL && index < count; index++) {
        size_t part = strlen(parts[index]);
        memcpy(end, parts[index], part);
        end += part;
    }
    if (joined != NULL) {
        *end = '\0';
    }
    return joined;
}

static int is_control(unsigned char character) {
    return character < ' ' || character == DELETE_CHARACTER;
}

/** Whether the UTF-8 at text begins with U+0080 to U+009F, a line or paragraph separator, or a mark that turns text round. */
static int begins_with_unseen(const char *text) {
    const unsigned char *at = (const unsigned char *)text;
    if (at[0] == 0xC2) {
        return at[1] >= 0x80 && at[1] <= 0x9F;
    }
    if (at[0] == 0xD8) {
        return at[1] == 0x9C;
    }
    if (at[0] != 0xE2) {
        return 0;
    }
    return (at[1] == 0x80 && (at[2] == 0x8E || at[2] == 0x8F || (at[2] >= 0xA8 && at[2] <= 0xAE))) ||
           (at[1] == 0x81 && at[2] >= 0xA6 && at[2] <= 0xA9);
}

int is_sendable_text(const char *text) {
    size_t length = strlen(text);
    if (length == 0 || text[0] == ' ' || text[length - 1] == ' ') {
        return 0;
    }
    for (size_t index = 0; index < length; index++) {
        if (is_control((unsigned char)text[index]) || begins_with_unseen(text + index)) {
            return 0;
        }
    }
    return 1;
}
