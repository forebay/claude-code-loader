#include "environment/session_settings.h"

#include <string.h>

#include "claude.h"
#include "cli/refusal.h"
#include "environment/sandbox_paths.h"
#include "environment/settings_arguments.h"
#include "environment/settings_layers.h"
#include "environment/settings_rules.h"
#include "environment/variable_names.h"
#include "program/environment.h"
#include "spisor/allocation.h"
#include "spisor/path.h"
#include "system.h"
#include "temporary_folder.h"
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

/** The variable at index of those that say whom Claude Code asks; NULL behind the last. */
static const char *settled_name(size_t index) {
    static const char *const SETTLED[] = {CLAUDE_ADDRESS_VARIABLE, CLAUDE_SOCKET_VARIABLE,  CLAUDE_HOST_VARIABLE,
                                          CLAUDE_HEADERS_VARIABLE, "NO_PROXY", "no_proxy"};
    static const char *const SERVICES[] = CLAUDE_OTHER_SERVICES;
    size_t count = sizeof SETTLED / sizeof *SETTLED;
    if (index < count) {
        return SETTLED[index];
    }
    return index - count < sizeof SERVICES / sizeof *SERVICES ? SERVICES[index - count] : NULL;
}

static const char *settled_value(const cJSON *environment, const char *name) {
    const char *value = spisor_program_variable(environment, name);
    return value == NULL ? "" : value;
}

int settle_environment(cJSON *environment) {
    const char *name;
    for (size_t index = 0; (name = settled_name(index)) != NULL; index++) {
        if (spisor_program_variable(environment, name) == NULL && !spisor_program_set_variable(environment, name, "")) {
            return 0;
        }
    }
    return 1;
}

/** What environment holds under each of the variables that say whom Claude Code asks, emptied for none, and ours; freed. */
static cJSON *settled_variables(const cJSON *environment, const cJSON *ours) {
    cJSON *settled = cJSON_Duplicate(ours, 1);
    int are_settled = settled != NULL;
    const char *name;
    for (size_t index = 0; (name = settled_name(index)) != NULL; index++) {
        are_settled = are_settled && cJSON_AddStringToObject(settled, name, settled_value(environment, name)) != NULL;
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

/** The folder of the file Claude Code reads given from, the value of `--settings`, freed; NULL when memory runs out. */
static char *folder_of(const claude_session *session, const char *given) {
    const char *segments[3] = {session->folder, given, ".."};
    int is_absolute = spisor_path_is_absolute(IS_WINDOWS, given);
    return is_json_argument(given) ? claude_temporary_folder(session->environment)
                                   : spisor_path_join(IS_WINDOWS, segments + is_absolute, 3 - (size_t)is_absolute);
}

/** Has every path of settings that is read from the folder of its file mean the same from another. */
static int write_out(cJSON *settings, const claude_session *session, const char *given) {
    if (given == NULL || given[0] == '\0') {
        return 1;
    }
    char *folder = folder_of(session, given);
    int are_written = folder != NULL && write_out_rules(settings, folder) && write_out_sandbox_paths(settings, folder);
    spisor_memory_release(folder);
    return are_written;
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
                    write_out(settings, session, arguments.settings);
    cJSON_Delete(settled);
    if (are_whole) {
        return settings;
    }
    cJSON_Delete(settings);
    return NULL;
}
