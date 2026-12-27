#include "users_environment.h"

#include "claude.h"
#include "environment/own_header.h"
#include "environment/own_proxy.h"
#include "environment/variable_names.h"
#include "layers.h"
#include "program/environment.h"

cJSON *users_environment(const cJSON *environment) {
    cJSON *users = layers_users_environment(environment);
    if (users != NULL && !forget_upstream(users)) {
        cJSON_Delete(users);
        return NULL;
    }
    return users;
}

/** Whether what a launch puts under name, or finds there, may be a secret. */
static int may_hold_secret(const char *name) {
    static const char *const SECRETS[] = {CLAUDE_KEY_VARIABLE, CLAUDE_TOKEN_VARIABLE, CLAUDE_LOGIN_TOKEN_VARIABLE, CLAUDE_HEADERS_VARIABLE};
    int is_secret = is_proxy_variable(name);
    for (size_t index = 0; index < sizeof SECRETS / sizeof *SECRETS; index++) {
        is_secret = is_secret || is_variable(name, SECRETS[index]);
    }
    return is_secret;
}

/** users as the note may tell of them, freed: with every secret as environment has it, which is then no difference; NULL when memory runs out. */
static cJSON *tellable_of(const cJSON *users, const cJSON *environment) {
    cJSON *tellable = cJSON_Duplicate(users, 1);
    int is_whole = tellable != NULL;
    const cJSON *variable;
    cJSON_ArrayForEach(variable, environment) {
        is_whole = is_whole && (!may_hold_secret(variable->string) ||
                                spisor_program_set_variable(tellable, variable->string, variable->valuestring));
    }
    if (!is_whole) {
        cJSON_Delete(tellable);
        return NULL;
    }
    forget_variable(tellable, CLAUDE_ADDRESS_VARIABLE);
    return tellable;
}

int add_note_without_secrets(cJSON *environment, const cJSON *users) {
    cJSON *tellable = tellable_of(users, environment);
    int is_added = tellable != NULL && layers_add_note(environment, tellable);
    cJSON_Delete(tellable);
    return is_added;
}
