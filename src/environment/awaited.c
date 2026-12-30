#include "environment/awaited.h"

#include "claude.h"
#include "environment/lines.h"
#include "front_door.h"
#include "program/environment.h"

int count_awaited_models(const model_sizes *sizes, session_models *models) {
    if (models->awaited == NULL || models->fallback != NULL) {
        return 1;
    }
    int known = add_unlisted_known(sizes, models->ids);
    models->assumes = known == 0;
    return known >= 0;
}

static int warn_of_open(cJSON *warnings, const session_models *models, const char *tokens, int is_assumed) {
    const char *parts[8] = {models->awaited,
                            " may still join this session and nothing is mapped, so which model answers a tier is decided at "
                            "every request, while the context counts as ",
                            tokens, " tokens throughout",
                            is_assumed ? ", assumed because the size of what " : "",
                            is_assumed ? models->awaited : "", is_assumed ? " offers is not known yet" : "",
                            ": to settle it, map a tier in " FRONT_DOOR_MODEL_MAP};
    return add_first_line(warnings, parts, 8);
}

static int warn_of_settled(cJSON *warnings, const char *awaited) {
    const char *parts[2] = {awaited,
                            " may still join this session, but each tier you did not map stays with the model that answers it "
                            "now: to choose another, map it in " FRONT_DOOR_MODEL_MAP};
    return add_first_line(warnings, parts, 2);
}

/** Whether a model stands beside the user's own login in any slot. */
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
static int warn_of_login_meanwhile(cJSON *warnings, const char *awaited) {
    const char *parts[2] = {awaited, " is not there yet, so until it has joined your own login answers the models set to both: "
                                     "wait with your first prompt, or take the login out of " FRONT_DOOR_MODEL_MAP};
    return add_first_line(warnings, parts, 2);
}

int warn_of_awaited(const cJSON *environment, const session_models *models, cJSON *warnings) {
    const char *tokens = spisor_program_variable(environment, CLAUDE_WINDOW_VARIABLE);
    if (models->awaited == NULL) {
        return 1;
    }
    if (is_any_beside_login(models->own_login) && !warn_of_login_meanwhile(warnings, models->awaited)) {
        return 0;
    }
    if (models->is_open && tokens != NULL) {
        int is_assumed = models->assumes && token_count(environment, CLAUDE_WINDOW_VARIABLE) == CLAUDE_ASSUMED_WINDOW;
        return warn_of_open(warnings, models, tokens, is_assumed);
    }
    return !models->are_settled || warn_of_settled(warnings, models->awaited);
}
