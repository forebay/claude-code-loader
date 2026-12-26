#include "own_login.h"

#include <string.h>

#include "claude.h"
#include "program/environment.h"
#include "spisor/allocation.h"
#include "spisor/json_file.h"
#include "spisor/path.h"
#include "system.h"
#include "text.h"

static int is_space(char character) {
    return character == ' ' || (character >= '\t' && character <= '\r');
}

static int has_text(const char *value) {
    for (; value != NULL && *value != '\0'; value++) {
        if (!is_space(*value)) {
            return 1;
        }
    }
    return 0;
}

static int is_named_by_a_variable(const cJSON *environment) {
    return has_text(spisor_program_variable(environment, CLAUDE_KEY_VARIABLE)) ||
           has_text(spisor_program_variable(environment, CLAUDE_LOGIN_TOKEN_VARIABLE));
}

/** Whether value, trimmed of space, holds text other than placeholder. */
static int is_other_token(const char *value, const char *placeholder) {
    if (!has_text(value)) {
        return 0;
    }
    while (is_space(*value)) {
        value++;
    }
    size_t length = strlen(value);
    while (is_space(value[length - 1])) {
        length--;
    }
    return length != strlen(placeholder) || strncmp(value, placeholder, length) != 0;
}

/** Whether value counts as something in JavaScript, which Claude Code is written in. */
static int is_truthy(const cJSON *value) {
    if (value == NULL || cJSON_IsNull(value) || cJSON_IsFalse(value)) {
        return 0;
    }
    if (cJSON_IsNumber(value)) {
        return value->valuedouble != 0 && value->valuedouble == value->valuedouble;
    }
    return !cJSON_IsString(value) || value->valuestring[0] != '\0';
}

/** What the file the segments name holds, freed by the caller; NULL for none or one that cannot be read. */
static cJSON *read_joined(const char *const *segments, size_t count, int *is_out_of_memory) {
    char *path = spisor_path_join(IS_WINDOWS, segments, count);
    spisor_json_file_state state = SPISOR_JSON_FILE_UNREADABLE;
    cJSON *held = path == NULL ? NULL : spisor_read_json_file(path, &state);
    *is_out_of_memory |= path == NULL || state == SPISOR_JSON_FILE_OUT_OF_MEMORY;
    spisor_memory_release(path);
    return held;
}

/** @implNote A folder the user set replaces their home rather than adding a second place to look, as in Claude Code. */
static cJSON *read_state_file(const cJSON *environment, int *is_out_of_memory) {
    const char *configured = spisor_program_variable(environment, CLAUDE_HOME_VARIABLE);
    const char *segments[2] = {has_text(configured) ? configured : spisor_program_user_home(environment), CLAUDE_STATE_FILE};
    return segments[0] == NULL ? NULL : read_joined(segments, 2, is_out_of_memory);
}

static cJSON *read_token_file(const cJSON *environment, int *is_out_of_memory) {
    static const char *const FOLDERS[2] = {CLAUDE_TOKEN_HOME_VARIABLE, CLAUDE_HOME_VARIABLE};
    for (size_t index = 0; index < 2; index++) {
        const char *segments[2] = {spisor_program_variable(environment, FOLDERS[index]), CLAUDE_TOKEN_FILE};
        if (has_text(segments[0])) {
            return read_joined(segments, 2, is_out_of_memory);
        }
    }
    const char *segments[3] = {spisor_program_user_home(environment), CLAUDE_HOME_FOLDER, CLAUDE_TOKEN_FILE};
    return segments[0] == NULL ? NULL : read_joined(segments, 3, is_out_of_memory);
}

static int is_emptied(const cJSON *login, const char *token) {
    const char *value = json_text(login, token);
    return value != NULL && value[0] == '\0';
}

static int has_emptied_tokens(const cJSON *environment, int *is_out_of_memory) {
    cJSON *held = read_token_file(environment, is_out_of_memory);
    const cJSON *login = member(held, CLAUDE_TOKEN_FILE_LOGIN);
    int are_emptied = is_emptied(login, "accessToken") && is_emptied(login, "refreshToken");
    cJSON_Delete(held);
    return are_emptied;
}

static int has_login_on_disk(const cJSON *environment, int is_on_mac, int *is_out_of_memory) {
    cJSON *state = read_state_file(environment, is_out_of_memory);
    int has_key = is_truthy(member(state, CLAUDE_STATE_FILE_KEY));
    int has_account = is_truthy(member(state, CLAUDE_STATE_FILE_ACCOUNT));
    cJSON_Delete(state);
    return has_key || (has_account && (is_on_mac || !has_emptied_tokens(environment, is_out_of_memory)));
}

int has_own_login(const cJSON *environment, const char *placeholder, int is_on_mac, int *is_out_of_memory) {
    return is_named_by_a_variable(environment) ||
           is_other_token(spisor_program_variable(environment, CLAUDE_TOKEN_VARIABLE), placeholder) ||
           has_login_on_disk(environment, is_on_mac, is_out_of_memory);
}
