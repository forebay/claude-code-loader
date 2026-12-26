#include "environment/variables.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "claude.h"
#include "environment/compaction.h"
#include "environment/lines.h"
#include "environment/window.h"
#include "front_door.h"
#include "program/environment.h"
#include "text.h"

#define SETTING_RECORD "variables"

/** A variable that switches something of Claude Code's off, and whether a user with a login of their own keeps that. */
typedef struct session_switch {
    const char *variable;
    int is_kept_with_own_login;
} session_switch;

static int add_unless_set(cJSON *environment, const char *name, const char *value) {
    return spisor_program_variable(environment, name) != NULL ||
           cJSON_AddStringToObject(environment, name, value) != NULL;
}

double token_count(const cJSON *environment, const char *name) {
    const char *value = spisor_program_variable(environment, name);
    size_t digits = value == NULL ? 0 : strspn(value, "0123456789");
    if (digits == 0) {
        return 0;
    }
    const char *suffix = value + digits;
    double unit = *suffix == 'k' || *suffix == 'K' ? 1000 : *suffix == 'm' || *suffix == 'M' ? 1000000 : 1;
    return suffix[unit > 1] == '\0' ? strtod(value, NULL) * unit : 0;
}

/** Shortens the replies for a window under which Claude Code's own would leave no room; 0 when memory runs out. */
static int add_output(cJSON *environment, const smallest_model *smallest) {
    double output = floor(smallest->window * CLAUDE_REPLY_SHARE);
    char tokens[32];
    if (output < 1 || smallest->window >= CLAUDE_REPLY_BELOW_WINDOW) {
        return 1;
    }
    if (smallest->output > 0 && smallest->output < output) {
        output = smallest->output;
    }
    snprintf(tokens, sizeof tokens, "%.0f", output);
    return add_unless_set(environment, CLAUDE_REPLY_VARIABLE, tokens);
}

static int warn_of_unusable(cJSON *warnings, const smallest_model *smallest) {
    char window[32];
    const char *parts[4] = {smallest->id, " has a context of ", window,
                            " tokens, too small for " CLAUDE_LABEL
                            ", which will drop most of the conversation at nearly every turn"};
    if (smallest->window >= CLAUDE_SMALLEST_USABLE_WINDOW) {
        return 1;
    }
    snprintf(window, sizeof window, "%.0f", smallest->window);
    return add_first_line(warnings, parts, 4);
}

static int is_reply_limited(const smallest_model *smallest) {
    return smallest->window < CLAUDE_REPLY_BELOW_WINDOW;
}

/**
 * Whether the smallest model holds back something else that answers: a larger one, or one of Claude Code's own, which
 * keeps its own context and is held by the reply limit alone.
 */
static int is_shrinking(const session_facts *facts, const smallest_model *smallest) {
    const cJSON *id;
    cJSON_ArrayForEach(id, facts->models->ids) {
        double window = told_size(&facts->sizes, id->valuestring).window;
        if ((window > 0 ? window : CLAUDE_ASSUMED_WINDOW) > smallest->window) {
            return 1;
        }
    }
    return facts->models->has_own && is_reply_limited(smallest);
}

/** Names a model the user never chose that limits what else answers, and where to choose. */
static int warn_of_unchosen(cJSON *warnings, const session_facts *facts, const smallest_model *smallest,
                            const char *tokens) {
    const char *parts[5] = {smallest->id, " sets the limits of this whole session, a context of ", tokens,
                            is_reply_limited(smallest) ? " tokens and shorter replies" : " tokens",
                            ", though nobody mapped it, because nothing is mapped and it is the smallest model that "
                            "answers: to choose, map a tier in " FRONT_DOOR_MODEL_MAP};
    if (facts->models->fallback != NULL || facts->models->is_open || !is_shrinking(facts, smallest)) {
        return 1;
    }
    return add_first_line(warnings, parts, 5);
}

static int warn_of_silence(cJSON *warnings, const char *address, const char *tokens) {
    const char *parts[4] = {address, CLAUDE_MODELS_PATH " did not list the models, so a context of ", tokens,
                            " tokens counts for this session: start again, or set " CLAUDE_WINDOW_VARIABLE " yourself"};
    return add_line(warnings, parts, 4);
}

/** Has *smallest be what an awaited provider may offer, with the assumed window, unless a smaller one answers already. */
static void count_unknown(const session_models *models, smallest_model *smallest) {
    if (models->assumes && (smallest->id == NULL || smallest->window > CLAUDE_ASSUMED_WINDOW)) {
        *smallest = (smallest_model){models->awaited, CLAUDE_ASSUMED_WINDOW, 0};
    }
}

/** Hands the window of the smallest mapped model and says when it cannot be used. */
static int add_found_window(cJSON *environment, const session_facts *facts, smallest_model *smallest, cJSON *warnings) {
    char tokens[32];
    if (!smallest_window(&facts->sizes, facts->models->ids, smallest, warnings)) {
        return 0;
    }
    count_unknown(facts->models, smallest);
    if (smallest->id == NULL) {
        return 1;
    }
    snprintf(tokens, sizeof tokens, "%.0f", smallest->window);
    return (facts->sizes.listing != NULL || warn_of_silence(warnings, facts->address, tokens)) &&
           add_unless_set(environment, CLAUDE_WINDOW_VARIABLE, tokens) &&
           warn_of_unchosen(warnings, facts, smallest, tokens) && warn_of_unusable(warnings, smallest);
}

/**
 * @implNote The variable for the reply holds for every model Claude Code asks for, its own on the user's login too, so it
 * is not handed where that login answers: the front door lowers the reply for whoever has a small model there.
 */
static int add_limits(cJSON *environment, const session_facts *facts, cJSON *warnings) {
    smallest_model smallest = {NULL, 0, 0};
    if (facts->address == NULL) {
        return 1;
    }
    if (spisor_program_variable(environment, CLAUDE_WINDOW_VARIABLE) != NULL) {
        smallest.window = token_count(environment, CLAUDE_WINDOW_VARIABLE);
    } else if (!add_found_window(environment, facts, &smallest, warnings)) {
        return 0;
    }
    return (cJSON_GetArraySize(facts->models->own_login) > 0 || add_output(environment, &smallest)) &&
           add_compaction(environment, facts, warnings);
}

static int warn_of_setting(cJSON *warnings, const char *name) {
    const char *parts[3] = {"the setting " SETTING_RECORD ".", name, " is neither true nor false, so its default holds"};
    return add_line(warnings, parts, 3);
}

/**
 * Adds the variables that switch something of Claude Code's off, each unless its setting says otherwise.
 *
 * @implNote Any value switches it off, "0" too, so a switch the user turned back is left out.
 */
static int add_switches(cJSON *environment, const session_facts *facts, cJSON *warnings) {
    static const session_switch SWITCHES[] = {CLAUDE_SESSION_SWITCHES};
    for (size_t index = 0; index < sizeof SWITCHES / sizeof *SWITCHES; index++) {
        const char *name = SWITCHES[index].variable;
        const cJSON *chosen = member(member(facts->settings, SETTING_RECORD), name);
        if (chosen != NULL && !cJSON_IsBool(chosen) && !warn_of_setting(warnings, name)) {
            return 0;
        }
        int is_on = cJSON_IsBool(chosen) ? cJSON_IsTrue(chosen)
                                         : facts->is_handed_placeholder || !SWITCHES[index].is_kept_with_own_login;
        if (is_on && !add_unless_set(environment, name, "1")) {
            return 0;
        }
    }
    return 1;
}

int add_session_variables(cJSON *environment, const session_facts *facts, cJSON *warnings) {
    int is_mapped = cJSON_GetArraySize(facts->models->ids) > 0 || facts->models->is_open;
    if (is_mapped && !add_unless_set(environment, CLAUDE_START_TIER_VARIABLE, CLAUDE_START_TIER)) {
        return 0;
    }
    if (!facts->has_provider) {
        return 1;
    }
    return (!is_mapped || add_limits(environment, facts, warnings)) && add_switches(environment, facts, warnings);
}
