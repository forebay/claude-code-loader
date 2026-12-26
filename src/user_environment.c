#include "user_environment.h"

#include <string.h>

#include "spisor/allocation.h"

static char folded(char letter) {
    return IS_WINDOWS && letter >= 'a' && letter <= 'z' ? (char)(letter - 'a' + 'A') : letter;
}

static int is_same_name(const char *left, const char *right) {
    while (*left != '\0' && folded(*left) == folded(*right)) {
        left++;
        right++;
    }
    return folded(*left) == folded(*right);
}

const char *environment_value(const cJSON *environment, const char *name) {
    const cJSON *variable;
    cJSON_ArrayForEach(variable, environment) {
        if (cJSON_IsString(variable) && is_same_name(variable->string, name)) {
            return variable->valuestring;
        }
    }
    return NULL;
}

int set_environment_value(cJSON *environment, const char *name, const char *value) {
    cJSON *variable = environment->child;
    while (variable != NULL) {
        cJSON *next = variable->next;
        if (is_same_name(variable->string, name)) {
            cJSON_Delete(cJSON_DetachItemViaPointer(environment, variable));
        }
        variable = next;
    }
    return cJSON_AddStringToObject(environment, name, value) != NULL;
}

int environment_holds(const cJSON *environment, const char *name) {
    return environment_value(environment, name) != NULL;
}

const char *environment_filled_value(const cJSON *environment, const char *name) {
    const char *value = environment_value(environment, name);
    return value == NULL || value[0] == '\0' ? NULL : value;
}

/** @implNote On Windows USERPROFILE goes first, since Git Bash sets HOME to a path no Windows program can open. */
const char *environment_user_home(const cJSON *environment) {
    const char *profile = IS_WINDOWS ? environment_filled_value(environment, "USERPROFILE") : NULL;
    return profile != NULL ? profile : environment_filled_value(environment, "HOME");
}

runtime_variable *environment_variables(const cJSON *environment, size_t *count) {
    size_t most = (size_t)cJSON_GetArraySize(environment);
    runtime_variable *variables = spisor_memory_allocate_zeroed(most + 1, sizeof *variables);
    const cJSON *variable;
    *count = 0;
    if (variables == NULL) {
        return NULL;
    }
    cJSON_ArrayForEach(variable, environment) {
        if (cJSON_IsString(variable)) {
            variables[*count].name = variable->string;
            variables[(*count)++].value = variable->valuestring;
        }
    }
    return variables;
}
