#include "said.h"

#include <string.h>

#include "cli/refusal.h"
#include "program/asker.h"
#include "program/command_answer.h"
#include "text.h"

/** Where the last line of text that is not blank begins; the start of text when all are. */
static char *last_line(char *text) {
    size_t end = strlen(text);
    while (end > 0 && strchr(" \t\r\n", text[end - 1]) != NULL) {
        end--;
    }
    while (end > 0 && text[end - 1] != '\n') {
        end--;
    }
    return text + end;
}

cJSON *said_of_change(const cli_quiet_answer *answer, const char *command, cJSON **refusal) {
    cli_quiet_answer result = *answer;
    cJSON *why = NULL;
    result.output = last_line(answer->output);
    cJSON *value = spisor_program_said_json(&result, command, &why);
    const char *message = json_text(why, "message");
    if (message != NULL) {
        *refusal = cli_refusal(&message, 1, SPISOR_PROGRAM_LOOK_AGAIN);
    }
    cJSON_Delete(why);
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
