#include "own_login.h"

#include <string.h>

#include "claude.h"
#include "folder_names.h"
#include "now.h"
#include "program/environment.h"
#include "spisor/allocation.h"
#include "spisor/file.h"
#include "spisor/json_file.h"
#include "spisor/path.h"
#include "system.h"
#include "text.h"

static int is_space(char character) {
    return character == ' ' || (character >= '\t' && character <= '\r');
}

/** Whether value, trimmed of space, holds text other than placeholder. */
static int is_other_token(const char *value, const char *placeholder) {
    if (is_blank(value)) {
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

/** Whether path is a file that is not empty, or may be, as it cannot be read; 0 with *is_out_of_memory set to 1 when memory runs out. */
static int may_have_content(const char *path, int *is_out_of_memory) {
    size_t length = 0;
    spisor_read_outcome outcome = SPISOR_READ_FAILED;
    uint8_t *content = spisor_read_file_reporting(path, &length, &outcome);
    *is_out_of_memory |= outcome == SPISOR_READ_OUT_OF_MEMORY;
    spisor_memory_release(content);
    if (content != NULL || *is_out_of_memory) {
        return content != NULL && length > 0;
    }
    spisor_file_presence presence = spisor_probe_file(path);
    *is_out_of_memory = presence == SPISOR_FILE_OUT_OF_MEMORY;
    int may_be_file = presence != SPISOR_FILE_MISSING && !*is_out_of_memory && !is_folder(path, is_out_of_memory);
    return may_be_file && !*is_out_of_memory;
}

/** The older state file where Claude Code goes by it, freed; NULL for none, or as may_have_content. */
static char *older_state_file(const char *configured, const char *home, int *is_out_of_memory) {
    const char *in_configured[2] = {configured, CLAUDE_OLDER_STATE_FILE};
    const char *in_home[3] = {home, CLAUDE_HOME_FOLDER, CLAUDE_OLDER_STATE_FILE};
    if (configured == NULL && home == NULL) {
        return NULL;
    }
    char *path = configured != NULL ? spisor_path_join(IS_WINDOWS, in_configured, 2) : spisor_path_join(IS_WINDOWS, in_home, 3);
    *is_out_of_memory |= path == NULL;
    if (path == NULL || may_have_content(path, is_out_of_memory)) {
        return path;
    }
    spisor_memory_release(path);
    return NULL;
}

/** @implNote A folder the user set replaces their home rather than adding a second place to look, as in Claude Code. */
int claude_state_file(const cJSON *environment, char **path) {
    const char *configured = filled_text(spisor_program_variable(environment, CLAUDE_HOME_VARIABLE));
    int is_out_of_memory = 0;
    *path = older_state_file(configured, spisor_program_user_home(environment), &is_out_of_memory);
    if (*path != NULL || is_out_of_memory) {
        return !is_out_of_memory;
    }
    const char *segments[2] = {configured != NULL ? configured : spisor_program_user_home(environment), CLAUDE_STATE_FILE};
    *path = segments[0] == NULL ? NULL : spisor_path_join(IS_WINDOWS, segments, 2);
    return segments[0] == NULL || *path != NULL;
}

int is_older_state_file(const char *path) {
    size_t length = strlen(path);
    size_t name_length = strlen(CLAUDE_OLDER_STATE_FILE);
    return length >= name_length && strcmp(path + length - name_length, CLAUDE_OLDER_STATE_FILE) == 0;
}

static cJSON *read_state_file(const cJSON *environment, int *is_out_of_memory) {
    char *path = NULL;
    spisor_json_file_state state = SPISOR_JSON_FILE_ABSENT;
    int is_found = claude_state_file(environment, &path);
    cJSON *held = path == NULL ? NULL : spisor_read_json_file(path, &state);
    *is_out_of_memory |= !is_found || state == SPISOR_JSON_FILE_OUT_OF_MEMORY;
    spisor_memory_release(path);
    return held;
}

static cJSON *read_token_file(const cJSON *environment, int *is_out_of_memory) {
    static const char *const FOLDERS[2] = {CLAUDE_TOKEN_HOME_VARIABLE, CLAUDE_HOME_VARIABLE};
    for (size_t index = 0; index < 2; index++) {
        const char *segments[2] = {filled_text(spisor_program_variable(environment, FOLDERS[index])), CLAUDE_TOKEN_FILE};
        if (segments[0] != NULL) {
            return read_joined(segments, 2, is_out_of_memory);
        }
    }
    const char *segments[3] = {spisor_program_user_home(environment), CLAUDE_HOME_FOLDER, CLAUDE_TOKEN_FILE};
    return segments[0] == NULL ? NULL : read_joined(segments, 3, is_out_of_memory);
}

static int has_ended(const cJSON *login) {
    const cJSON *end = member(login, "expiresAt");
    return cJSON_IsNumber(end) && end->valuedouble <= (double)now_milliseconds();
}

/** Whether login may ask a model; Claude Code says "Not logged in" with one that may not. */
static int may_ask_a_model(const cJSON *login) {
    const cJSON *scope;
    cJSON_ArrayForEach(scope, member(login, "scopes")) {
        if (cJSON_IsString(scope) && strcmp(scope->valuestring, CLAUDE_MODEL_SCOPE) == 0) {
            return 1;
        }
    }
    return 0;
}

static int has_usable_tokens(const cJSON *environment, int *is_out_of_memory) {
    cJSON *held = read_token_file(environment, is_out_of_memory);
    const cJSON *login = member(held, CLAUDE_TOKEN_FILE_LOGIN);
    int can_be_renewed = filled_text(json_text(login, "refreshToken")) != NULL;
    int are_usable = filled_text(json_text(login, "accessToken")) != NULL && may_ask_a_model(login) &&
                     (can_be_renewed || !has_ended(login));
    cJSON_Delete(held);
    return are_usable;
}

static int has_account(const cJSON *environment, int *is_out_of_memory) {
    cJSON *state = read_state_file(environment, is_out_of_memory);
    int is_there = is_truthy(member(state, CLAUDE_STATE_FILE_ACCOUNT));
    cJSON_Delete(state);
    return is_there;
}

int has_kept_login(const cJSON *environment, int is_on_mac, int *is_out_of_memory) {
    return has_usable_tokens(environment, is_out_of_memory) || (is_on_mac && has_account(environment, is_out_of_memory));
}

int has_kept_key(const cJSON *environment, int *is_out_of_memory) {
    cJSON *state = read_state_file(environment, is_out_of_memory);
    int has_key = is_truthy(member(state, CLAUDE_STATE_FILE_KEY));
    cJSON_Delete(state);
    return has_key;
}

int has_bare_login(const cJSON *environment, const char *placeholder) {
    return !is_blank(spisor_program_variable(environment, CLAUDE_KEY_VARIABLE)) ||
           is_other_token(spisor_program_variable(environment, CLAUDE_TOKEN_VARIABLE), placeholder);
}

int has_own_login(const cJSON *environment, const char *placeholder, int is_on_mac, int *is_out_of_memory) {
    return has_bare_login(environment, placeholder) ||
           !is_blank(spisor_program_variable(environment, CLAUDE_LOGIN_TOKEN_VARIABLE)) ||
           has_kept_key(environment, is_out_of_memory) || has_kept_login(environment, is_on_mac, is_out_of_memory);
}
