#include "environment/address.h"

#include <string.h>

#include "claude.h"
#include "cli/refusal.h"
#include "front_door.h"
#include "own_login.h"
#include "program/environment.h"
#include "text.h"

/** The token Claude Code writes behind its own prefix, NULL when authorization holds none it can send. */
static const char *token_of(const char *authorization) {
    size_t length = strlen(CLAUDE_TOKEN_PREFIX);
    int is_whole = authorization != NULL && strncmp(authorization, CLAUDE_TOKEN_PREFIX, length) == 0 &&
                   is_sendable_text(authorization + length);
    return is_whole ? authorization + length : NULL;
}

static cJSON *no_token_refusal(void) {
    const char *message = "the setting " FRONT_DOOR_AUTHORIZATION_SETTING " of " FRONT_DOOR_PLUGIN
                          " holds no token after \"" CLAUDE_TOKEN_PREFIX "\", which " CLAUDE_LABEL
                          " writes in front of it, or one with a space at either end or a control character";
    return cli_refusal(&message, 1,
                       "set " FRONT_DOOR_AUTHORIZATION_SETTING " of " FRONT_DOOR_PLUGIN " to \"" CLAUDE_TOKEN_PREFIX
                       "\" followed by any token, with no space at either end and no control character");
}

cJSON *environment_with(const cJSON *base, const cJSON *over) {
    cJSON *whole = cJSON_Duplicate(base, 1);
    const cJSON *variable;
    int is_whole = whole != NULL;
    cJSON_ArrayForEach(variable, over) {
        is_whole = is_whole && spisor_program_set_variable(whole, variable->string, variable->valuestring);
    }
    if (!is_whole) {
        cJSON_Delete(whole);
        return NULL;
    }
    return whole;
}

int has_settled_login(const settled_logins *logins, const char *placeholder, int is_on_mac, int *is_out_of_memory) {
    return logins->has_key_helper ||
           (logins->is_bare ? has_bare_login(logins->variables, placeholder)
                            : has_own_login(logins->variables, placeholder, is_on_mac, is_out_of_memory));
}

cJSON *environment_through(const cJSON *environment, const settled_logins *logins, const front_door *door,
                           int is_on_mac, cJSON **refusal) {
    const char *token = token_of(door->authorization);
    int is_out_of_memory = 0;
    *refusal = token == NULL ? no_token_refusal() : NULL;
    if (token == NULL) {
        return NULL;
    }
    int is_own = has_settled_login(logins, token, is_on_mac, &is_out_of_memory);
    cJSON *whole = is_out_of_memory ? NULL : cJSON_Duplicate(environment, 1);
    if (whole == NULL || !spisor_program_set_variable(whole, CLAUDE_ADDRESS_VARIABLE, door->asked_address) ||
        (!is_own && !spisor_program_set_variable(whole, CLAUDE_TOKEN_VARIABLE, token))) {
        cJSON_Delete(whole);
        return NULL;
    }
    return whole;
}

int is_handed_placeholder(const cJSON *environment, const front_door *door) {
    const char *token = token_of(door->authorization);
    const char *handed = spisor_program_variable(environment, CLAUDE_TOKEN_VARIABLE);
    return token != NULL && handed != NULL && strcmp(token, handed) == 0;
}
