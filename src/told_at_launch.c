#include "told_at_launch.h"

#include <stdio.h>
#include <string.h>

#include "program/environment.h"
#include "said.h"
#include "spisor/allocation.h"
#include "spisor/json_file.h"
#include "text.h"
#include "told_lines.h"
#include "visible_text.h"

/** Claude Code counts characters of UTF-16, of which a text has no more than bytes of UTF-8. */
#define MOST_SHOWN_BYTES 10000
#define LONGEST_NOTE 64
#define LONGEST_LINE 4000
#define CUT_MARK "..."

static cJSON *lines_left(const cJSON *environment) {
    const char *text = filled_text(spisor_program_variable(environment, TOLD_LINES_VARIABLE));
    spisor_json_file_state state;
    return text == NULL ? NULL : spisor_parse_json_text((const uint8_t *)text, strlen(text), &state);
}

/** Those of left that are texts, as they are seen, none when it is no array; NULL when memory runs out. */
static cJSON *seen_lines(const cJSON *left) {
    const cJSON *lines = cJSON_IsArray(left) ? left : NULL;
    cJSON *seen = cJSON_CreateArray();
    int is_whole = seen != NULL;
    const cJSON *line;
    cJSON_ArrayForEach(line, lines) {
        if (is_whole && cJSON_IsString(line)) {
            char *text = visible_text(line->valuestring);
            is_whole = text != NULL && add_text_to(seen, text);
            spisor_memory_release(text);
        }
    }
    return whole_or_nothing(seen, is_whole);
}

/** How much of line is shown, which ends with a whole character. */
static size_t shown_bytes(const char *line) {
    size_t length = strlen(line);
    if (length <= LONGEST_LINE) {
        return length;
    }
    length = LONGEST_LINE;
    while (length > 0 && ((unsigned char)line[length] & 0xC0) == 0x80) {
        length--;
    }
    return length;
}

/** Writes to message, of MOST_SHOWN_BYTES, the lines from the first on that fit, and how many do not. */
static void write_message(char *message, const cJSON *lines) {
    size_t length = 0;
    int left = cJSON_GetArraySize(lines);
    const cJSON *line = lines->child;
    while (line != NULL) {
        size_t shown = shown_bytes(line->valuestring);
        const char *mark = line->valuestring[shown] == '\0' ? "" : CUT_MARK;
        if (length + shown + sizeof CUT_MARK + LONGEST_NOTE + 1 >= MOST_SHOWN_BYTES) {
            break;
        }
        length += (size_t)snprintf(message + length, MOST_SHOWN_BYTES - length, "%s%.*s%s", length == 0 ? "" : "\n", (int)shown,
                                   line->valuestring, mark);
        line = line->next;
        left--;
    }
    if (left > 0) {
        snprintf(message + length, MOST_SHOWN_BYTES - length, "\n(%d more, which cc wrote before Claude Code started)", left);
    }
}

static char *answer_with(const cJSON *lines) {
    char *message = spisor_memory_allocate(MOST_SHOWN_BYTES);
    cJSON *answer = message == NULL ? NULL : cJSON_CreateObject();
    char *text = NULL;
    if (answer != NULL) {
        write_message(message, lines);
        text = cJSON_AddStringToObject(answer, "systemMessage", message) == NULL ? NULL : cJSON_PrintUnformatted(answer);
    }
    cJSON_Delete(answer);
    spisor_memory_release(message);
    return text;
}

char *told_at_launch(const cJSON *environment) {
    cJSON *left = lines_left(environment);
    cJSON *lines = seen_lines(left);
    char *answer = cJSON_GetArraySize(lines) == 0 ? NULL : answer_with(lines);
    cJSON_Delete(lines);
    cJSON_Delete(left);
    return answer;
}
