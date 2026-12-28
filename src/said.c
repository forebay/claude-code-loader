#include "said.h"

#include <stdio.h>
#include <string.h>

#include "ask.h"
#include "claude.h"
#include "cli/refusal.h"
#include "spisor/allocation.h"
#include "spisor/json_file.h"
#include "text.h"

static cJSON *refuse(const char *words, const char *what, const char *detail) {
    const char *message[4] = {CLAUDE_BINARY " ", words, what, detail};
    const char *fix[3] = {"run `" CLAUDE_BINARY " ", words, "` in a terminal of its own to see all it says"};
    char *joined = spisor_joined_text(fix, 3);
    cJSON *refusal = joined == NULL ? NULL : cli_refusal(message, 4, joined);
    spisor_memory_release(joined);
    return refusal;
}

static int is_space(char character) {
    return character == ' ' || character == '\t' || character == '\r' || character == '\n';
}

/** The last line of text that is not blank, without the space around it, freed by the caller; NULL when memory runs out. */
static char *last_line(const char *text) {
    size_t end = strlen(text);
    while (end > 0 && is_space(text[end - 1])) {
        end--;
    }
    size_t start = end;
    while (start > 0 && text[start - 1] != '\n') {
        start--;
    }
    while (start < end && is_space(text[start])) {
        start++;
    }
    char *line = spisor_memory_allocate(end - start + 1);
    if (line != NULL) {
        memcpy(line, text + start, end - start);
        line[end - start] = '\0';
    }
    return line;
}

cJSON *said_failure(const cli_quiet_answer *answer, const char *words) {
    char code[32];
    char *line = last_line(answer->errors);
    snprintf(code, sizeof code, "%d", answer->exit_code);
    cJSON *refusal = line == NULL      ? NULL
                     : line[0] == '\0' ? refuse(words, " ended with ", code)
                                       : refuse(words, " failed: ", line);
    spisor_memory_release(line);
    return refusal;
}

/** @implNote An exit code tells nothing of the JSON: `auth status` ends with 1 when nobody is signed in. */
static cJSON *parsed(const cli_quiet_answer *answer, const char *text, const char *words, cJSON **refusal) {
    spisor_json_file_state state;
    if (answer->is_output_cut) {
        *refusal = refuse(words, " said more than can be read", "");
        return NULL;
    }
    cJSON *value = spisor_parse_json_text((const uint8_t *)text, strlen(text), &state);
    if (value == NULL && state != SPISOR_JSON_FILE_OUT_OF_MEMORY) {
        *refusal = answer->exit_code != 0 ? said_failure(answer, words)
                                          : refuse(words, " did not answer with JSON", "");
    }
    return value;
}

cJSON *said_json(const cli_quiet_answer *answer, const char *words, cJSON **refusal) {
    return parsed(answer, answer->output, words, refusal);
}

cJSON *said_of_change(const cli_quiet_answer *answer, const char *words, cJSON **refusal) {
    char *line = last_line(answer->output);
    cJSON *why = NULL;
    cJSON *value = line == NULL ? NULL : parsed(answer, line, words, &why);
    const char *message = json_text(why, "message");
    if (message != NULL) {
        *refusal = cli_refusal(&message, 1, CLAUDE_LOOK_AGAIN);
    }
    cJSON_Delete(why);
    spisor_memory_release(line);
    return value;
}

const cJSON *items_of(const cJSON *value) {
    return cJSON_IsArray(value) ? value : NULL;
}

cJSON *whole_or_nothing(cJSON *value, int is_whole) {
    if (is_whole) {
        return value;
    }
    cJSON_Delete(value);
    return NULL;
}

int add_new_item(cJSON *object, const char *name, cJSON *item) {
    if (item != NULL && cJSON_AddItemToObject(object, name, item)) {
        return 1;
    }
    cJSON_Delete(item);
    return 0;
}

int add_list_item(cJSON *list, cJSON *item) {
    if (item != NULL && cJSON_AddItemToArray(list, item)) {
        return 1;
    }
    cJSON_Delete(item);
    return 0;
}

int add_text_or_null(cJSON *to, const char *as, const cJSON *from, const char *name) {
    return add_optional_text(to, as, json_text(from, name));
}

int add_number_or_null(cJSON *to, const char *as, const cJSON *from, const char *name) {
    const cJSON *number = member(from, name);
    return (cJSON_IsNumber(number) ? cJSON_AddNumberToObject(to, as, number->valuedouble)
                                   : cJSON_AddNullToObject(to, as)) != NULL;
}
