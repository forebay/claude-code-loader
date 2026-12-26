#include "settings_file.h"

#include <stdint.h>
#include <string.h>

#include "naula/json.h"
#include "spisor/allocation.h"
#include "spisor/file.h"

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

static int is_blank(const uint8_t *text, size_t length) {
    for (size_t index = 0; index < length; index++) {
        if (text[index] == '\0' || strchr(" \t\r\n", text[index]) == NULL) {
            return 0;
        }
    }
    return 1;
}

cJSON *parse_settings_json(const uint8_t *text, size_t length, settings_file_state *state) {
    cJSON *held = NULL;
    const char *reason = NULL;
    if (is_blank(text, length)) {
        *state = SETTINGS_FILE_READ;
        return NULL;
    }
    naula_status status = naula_json_parse_keeping_last_value(text, length, &held, &reason);
    *state = held != NULL                    ? SETTINGS_FILE_READ
             : status == NAULA_OUT_OF_MEMORY ? SETTINGS_FILE_OUT_OF_MEMORY
                                             : SETTINGS_FILE_INVALID;
    return held;
}

static cJSON *parse_utf16(const uint8_t *bytes, size_t length, settings_file_state *state) {
    uint8_t *text = spisor_memory_allocate(length / 2 * MOST_UTF8_BYTES_OF_A_UNIT + 1);
    size_t written = 0;
    *state = SETTINGS_FILE_OUT_OF_MEMORY;
    if (text == NULL) {
        return NULL;
    }
    for (size_t at = 0; at + 1 < length;) {
        written += write_utf8(next_character(bytes, length, &at), text + written);
    }
    cJSON *held = parse_settings_json(text, written, state);
    spisor_memory_release(text);
    return held;
}

static int begins_with(const uint8_t *bytes, size_t length, const char *mark) {
    return length >= strlen(mark) && memcmp(bytes, mark, strlen(mark)) == 0;
}

int is_utf16_settings(const uint8_t *bytes, size_t length) {
    return begins_with(bytes, length, "\xFF\xFE");
}

size_t settings_mark_length(const uint8_t *bytes, size_t length) {
    return begins_with(bytes, length, "\xEF\xBB\xBF") ? 3 : 0;
}

cJSON *parse_settings_bytes(const uint8_t *bytes, size_t length, settings_file_state *state) {
    if (is_utf16_settings(bytes, length)) {
        return parse_utf16(bytes + 2, length - 2, state);
    }
    size_t mark = settings_mark_length(bytes, length);
    return parse_settings_json(bytes + mark, length - mark, state);
}

/** What a file whose bytes were not read is. */
static settings_file_state state_of_unread(const char *path, spisor_read_outcome outcome) {
    spisor_file_presence presence = outcome == SPISOR_READ_OUT_OF_MEMORY ? SPISOR_FILE_OUT_OF_MEMORY : spisor_probe_file(path);
    return presence == SPISOR_FILE_MISSING         ? SETTINGS_FILE_READ
           : presence == SPISOR_FILE_OUT_OF_MEMORY ? SETTINGS_FILE_OUT_OF_MEMORY
                                                   : SETTINGS_FILE_UNREADABLE;
}

cJSON *read_settings_file(const char *path, settings_file_state *state) {
    size_t length = 0;
    spisor_read_outcome outcome = SPISOR_READ_FAILED;
    uint8_t *bytes = spisor_read_file_reporting(path, &length, &outcome);
    if (bytes == NULL) {
        *state = state_of_unread(path, outcome);
        return NULL;
    }
    cJSON *held = parse_settings_bytes(bytes, length, state);
    spisor_memory_release(bytes);
    return held;
}
