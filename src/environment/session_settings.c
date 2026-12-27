#include "environment/session_settings.h"

#include <string.h>

#include "claude.h"
#include "cli/refusal.h"
#include "environment/settings_arguments.h"
#include "environment/settings_rules.h"
#include "environment/variable_names.h"
#include "program/environment.h"
#include "text.h"

static cJSON *unsure_refusal(void) {
    static const char *const MESSAGE = "a " CLAUDE_SETTINGS_ARGUMENT " stands behind an option cc does not know, and whether it is that "
                                       "option's value cannot be told, so nothing was started";
    return cli_refusal(&MESSAGE, 1, "put " CLAUDE_SETTINGS_ARGUMENT " right behind `cc`, or leave the option cc does not know out");
}

/** Takes each spelling of name that is one variable out of variables. */
static void forget_variable(cJSON *variables, const char *name) {
    cJSON *next = NULL;
    for (cJSON *variable = variables->child; variable != NULL; variable = next) {
        next = variable->next;
        if (is_variable(variable->string, name)) {
            cJSON_Delete(cJSON_DetachItemViaPointer(variables, variable));
        }
    }
}

static int settle_variable(cJSON *settled, const cJSON *environment, const char *name) {
    const char *value = spisor_program_variable(environment, name);
    return cJSON_AddStringToObject(settled, name, value == NULL ? "" : value) != NULL;
}

/** What environment holds under each of the variables that say whom Claude Code asks, emptied for none, and ours; freed. */
static cJSON *settled_variables(const cJSON *environment, const cJSON *ours) {
    static const char *const SETTLED[] = {CLAUDE_ADDRESS_VARIABLE, CLAUDE_SOCKET_VARIABLE,  CLAUDE_HOST_VARIABLE,
                                          CLAUDE_HEADERS_VARIABLE, "NO_PROXY", "no_proxy"};
    static const char *const SERVICES[] = CLAUDE_OTHER_SERVICES;
    cJSON *settled = cJSON_Duplicate(ours, 1);
    int are_settled = settled != NULL;
    for (size_t index = 0; index < sizeof SETTLED / sizeof *SETTLED; index++) {
        are_settled = are_settled && settle_variable(settled, environment, SETTLED[index]);
    }
    for (size_t index = 0; index < sizeof SERVICES / sizeof *SERVICES; index++) {
        are_settled = are_settled && settle_variable(settled, environment, SERVICES[index]);
    }
    if (are_settled) {
        return settled;
    }
    cJSON_Delete(settled);
    return NULL;
}

/** Sets settled over variables, which keep nothing that is one variable with any of it; 0 when memory runs out. */
static int set_over(cJSON *variables, const cJSON *settled) {
    int are_set = settled != NULL;
    const cJSON *variable;
    cJSON_ArrayForEach(variable, settled) {
        forget_variable(variables, variable->string);
    }
    cJSON_ArrayForEach(variable, settled) {
        are_set = are_set && cJSON_AddStringToObject(variables, variable->string, variable->valuestring) != NULL;
    }
    return are_set;
}

/** The `env` of settings, an empty one in place of none and of what is no object; NULL when memory runs out. */
static cJSON *variables_in(cJSON *settings) {
    cJSON *variables = cJSON_GetObjectItemCaseSensitive(settings, CLAUDE_ENVIRONMENT_SETTING);
    if (cJSON_IsObject(variables)) {
        return variables;
    }
    cJSON_DeleteItemFromObjectCaseSensitive(settings, CLAUDE_ENVIRONMENT_SETTING);
    return cJSON_AddObjectToObject(settings, CLAUDE_ENVIRONMENT_SETTING);
}

cJSON *session_settings(const claude_session *session, const cJSON *given, const cJSON *environment, const cJSON *ours,
                        cJSON **refusal) {
    const settings_arguments arguments = read_settings_arguments(session->arguments, session->argument_count);
    *refusal = arguments.is_settings_unsure ? unsure_refusal() : NULL;
    if (arguments.is_settings_unsure) {
        return NULL;
    }
    cJSON *settings = cJSON_IsObject(given) ? cJSON_Duplicate(given, 1) : cJSON_CreateObject();
    cJSON *variables = settings == NULL ? NULL : variables_in(settings);
    cJSON *settled = settled_variables(environment, ours);
    int are_whole = variables != NULL && set_over(variables, settled) &&
                    write_out_rules(settings, session->folder, arguments.settings);
    cJSON_Delete(settled);
    if (are_whole) {
        return settings;
    }
    cJSON_Delete(settings);
    return NULL;
}
