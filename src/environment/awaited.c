#include "environment/awaited.h"

#include <string.h>

#include "environment/lines.h"
#include "spisor/allocation.h"
#include "text.h"
#include "user_environment.h"

int count_awaited_models(const model_sizes *sizes, session_models *models) {
    if (models->awaited == NULL || models->fallback != NULL) {
        return 1;
    }
    int known = add_unlisted_known(sizes, models->ids);
    models->assumes = known == 0;
    return known >= 0;
}

static double count_of(const cJSON *object, const char *name) {
    const cJSON *count = member(object, name);
    return cJSON_IsNumber(count) ? count->valuedouble : 0;
}

static int warn_of_open(cJSON *warnings, const session_facts *facts, const char *tokens, int is_assumed) {
    const session_models *models = facts->models;
    const char *parts[8] = {models->awaited,
                            " may still join this session and nothing is mapped, so which model answers a tier is decided at "
                            "every request, while the context counts as ",
                            tokens, " tokens throughout",
                            is_assumed ? ", assumed because the size of what " : "",
                            is_assumed ? models->awaited : "", is_assumed ? " offers is not known yet" : "",
                            ": to settle it, map a tier in "};
    char *line = joined_text(parts, 8);
    const char *whole[2] = {line, facts->map_setting};
    int warned = line != NULL && add_first_line(warnings, whole, 2);
    spisor_memory_release(line);
    return warned;
}

static int warn_of_settled(cJSON *warnings, const session_facts *facts) {
    const char *parts[3] = {facts->models->awaited,
                            " may still join this session, but each tier you did not map stays with the model that answers it "
                            "now: to choose another, map it in ",
                            facts->map_setting};
    return add_first_line(warnings, parts, 3);
}

/** Whether a model stands beside the application's own login in any slot. */
static int is_any_beside_login(const cJSON *own_login) {
    const cJSON *beside;
    cJSON_ArrayForEach(beside, own_login) {
        if (cJSON_GetArraySize(beside) > 0) {
            return 1;
        }
    }
    return 0;
}

/** Says whose service answers meanwhile, as the user pays for that with their own login. */
static int warn_of_login_meanwhile(cJSON *warnings, const session_facts *facts) {
    const char *parts[3] = {facts->models->awaited, " is not there yet, so until it has joined your own login answers the models set to "
                            "both: wait with your first prompt, or take the login out of ", facts->map_setting};
    return add_first_line(warnings, parts, 3);
}

int warn_of_awaited(const cJSON *environment, const cJSON *standard, const session_facts *facts, cJSON *warnings) {
    const cJSON *variables = member(member(member(standard, "application"), "proxy"), "modelVariables");
    const char *name = json_text(member(variables, "window"), "variable");
    const char *tokens = name == NULL ? NULL : environment_value(environment, name);
    if (facts->models->awaited == NULL || facts->map_setting == NULL) {
        return 1;
    }
    if (is_any_beside_login(facts->models->own_login) && !warn_of_login_meanwhile(warnings, facts)) {
        return 0;
    }
    if (facts->models->is_open && tokens != NULL) {
        int is_assumed = facts->models->assumes && token_count(environment, name) == count_of(member(variables, "window"), "assumed");
        return warn_of_open(warnings, facts, tokens, is_assumed);
    }
    return !facts->models->are_settled || warn_of_settled(warnings, facts);
}
