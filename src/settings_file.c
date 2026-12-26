#include "settings_file.h"

#include <stdint.h>
#include <string.h>

#include "spisor/allocation.h"
#include "spisor/file.h"
#include "spisor/json_file.h"

#define REPLACEMENT_CHARACTER 0xFFFDu
#define MOST_UTF8_BYTES_OF_A_UNIT 3

static uint32_t unit_at(const uint8_t *bytes, size_t at) {
    return (uint32_t)bytes[at] | (uint32_t)bytes[at + 1] << 8;
}

/** The character of the UTF-16 at bytes + *at, *at moved past it; half a pair answers U+FFFD. */
static uint32_t next_character(const uint8_t *bytes, size_t length, size_t *at) {
    uint32_t first = unit_at(bytes, *at);
    *at += 2;
    if (first < 0xD800 || first > 0xDFFF) {
        return first;
    }
    uint32_t second = first < 0xDC00 && *at + 1 < length ? unit_at(bytes, *at) : 0;
    if (second < 0xDC00 || second > 0xDFFF) {
        return REPLACEMENT_CHARACTER;
    }
    *at += 2;
    return 0x10000 + ((first - 0xD800) << 10) + (second - 0xDC00);
}

static size_t write_utf8(uint32_t character, uint8_t *to) {
    static const uint8_t LEADS[5] = {0, 0, 0xC0, 0xE0, 0xF0};
    size_t count = character < 0x80 ? 1 : character < 0x800 ? 2 : character < 0x10000 ? 3 : 4;
    for (size_t index = count - 1; index > 0; index--) {
        to[index] = (uint8_t)(0x80 | (character & 0x3F));
        character >>= 6;
    }
    to[0] = (uint8_t)(LEADS[count] | character);
    return count;
}

static cJSON *parse_utf16(const uint8_t *bytes, size_t length, spisor_json_file_state *state) {
    uint8_t *text = spisor_memory_allocate(length / 2 * MOST_UTF8_BYTES_OF_A_UNIT + 1);
    size_t written = 0;
    *state = SPISOR_JSON_FILE_OUT_OF_MEMORY;
    if (text == NULL) {
        return NULL;
    }
    for (size_t at = 0; at + 1 < length;) {
        written += write_utf8(next_character(bytes, length, &at), text + written);
    }
    cJSON *held = spisor_parse_json_text(text, written, state);
    spisor_memory_release(text);
    return held;
}

static int begins_with(const uint8_t *bytes, size_t length, const char *mark) {
    return length >= strlen(mark) && memcmp(bytes, mark, strlen(mark)) == 0;
}

static cJSON *parse_settings(const uint8_t *bytes, size_t length, spisor_json_file_state *state) {
    if (begins_with(bytes, length, "\xFF\xFE")) {
        return parse_utf16(bytes + 2, length - 2, state);
    }
    size_t mark = begins_with(bytes, length, "\xEF\xBB\xBF") ? 3 : 0;
    return spisor_parse_json_text(bytes + mark, length - mark, state);
}

cJSON *read_settings_file(const char *path, int *is_out_of_memory) {
    size_t length = 0;
    spisor_read_outcome outcome = SPISOR_READ_FAILED;
    spisor_json_file_state state = SPISOR_JSON_FILE_UNREADABLE;
    uint8_t *bytes = spisor_read_file_reporting(path, &length, &outcome);
    cJSON *held = bytes == NULL ? NULL : parse_settings(bytes, length, &state);
    *is_out_of_memory |= outcome == SPISOR_READ_OUT_OF_MEMORY || state == SPISOR_JSON_FILE_OUT_OF_MEMORY;
    spisor_memory_release(bytes);
    return held;
}
