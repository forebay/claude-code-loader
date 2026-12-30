#include "environment/compaction.h"

#include <math.h>
#include <stdio.h>

#include "claude.h"
#include "environment/lines.h"
#include "environment/window.h"
#include "program/environment.h"

/** What a conversation may hold for a model to take it over, and how Claude Code is told. */
typedef struct shortening {
    double most;
    double window;
    double percent;
} shortening;

static int add_count(cJSON *environment, const char *name, double count) {
    char text[32];
    snprintf(text, sizeof text, "%.0f", count);
    return spisor_program_variable(environment, name) != NULL || cJSON_AddStringToObject(environment, name, text) != NULL;
}

/**
 * The smallest model that stands beside the own login, its id NULL for none; 0 when memory runs out. What it counts with
 * was warned of with the limits.
 */
static int smallest_beside(const session_facts *facts, smallest_model *smallest) {
    cJSON *ignored = cJSON_CreateArray();
    const cJSON *beside;
    int found = ignored != NULL;
    *smallest = (smallest_model){NULL, 0, 0};
    cJSON_ArrayForEach(beside, facts->models->own_login) {
        smallest_model one = {NULL, 0, 0};
        found = found && smallest_window(&facts->sizes, beside, &one, ignored);
        if (found && one.id != NULL && (smallest->id == NULL || one.window < smallest->window)) {
            *smallest = one;
        }
    }
    cJSON_Delete(ignored);
    return found;
}

static shortening shortening_for(const smallest_model *smallest) {
    double reply = floor(smallest->window * CLAUDE_REPLY_SHARE);
    double turn = CLAUDE_SHORTENING_KEPT - CLAUDE_SHORTENING_PERCENT_KEPT;
    if (smallest->output > 0 && smallest->output < reply) {
        reply = smallest->output;
    }
    shortening found = {fmax(smallest->window - reply - turn, 1), 0, 0};
    found.window = found.most + CLAUDE_SHORTENING_KEPT;
    if (found.window < CLAUDE_LEAST_SHORTENING) {
        found.window = CLAUDE_LEAST_SHORTENING;
        double share = floor(100 * found.most / (CLAUDE_LEAST_SHORTENING - CLAUDE_SHORTENING_PERCENT_KEPT));
        found.percent = fmin(fmax(share, 1), 100);
    }
    return found;
}

/** From how many tokens on a conversation is shortened, with the percentage the user set, 0 for none. */
static double end_of(const shortening *found, double users_percent) {
    double most = found->window - CLAUDE_SHORTENING_KEPT;
    double share = floor(users_percent * (found->window - CLAUDE_SHORTENING_PERCENT_KEPT) / 100);
    return users_percent > 0 && share < most ? share : found->percent > 0 && users_percent == 0 ? found->most : most;
}

/** Says that the percentage the user set lets a conversation outgrow the model id, and which one does not. */
static int warn_of_percent(cJSON *warnings, const char *id, double percent) {
    char most[32];
    const char *parts[5] = {"a conversation on your own login can outgrow ", id,
                            ", which then cannot take over from it, as you set " CLAUDE_SHORTENING_PERCENT_VARIABLE ": set it to ",
                            most, " or less, or put a model with a larger context there"};
    snprintf(most, sizeof most, "%.0f", percent);
    return add_line(warnings, parts, 5);
}

static int warn_of_shortening(cJSON *warnings, const char *id, double most) {
    char tokens[32];
    const char *parts[5] = {CLAUDE_LABEL " shortens a conversation on your own login once it holds about ", tokens,
                            " tokens, so that ", id,
                            " can take over from it: for longer ones put a model with a larger context there, or set "
                            CLAUDE_SHORTENING_VARIABLE " yourself"};
    snprintf(tokens, sizeof tokens, "%.0f", most < 1000 ? most : floor(most / 1000) * 1000);
    return add_line(warnings, parts, 5);
}

int add_compaction(cJSON *environment, const session_facts *facts, cJSON *warnings) {
    smallest_model smallest;
    if (spisor_program_variable(environment, CLAUDE_SHORTENING_VARIABLE) != NULL) {
        return 1;
    }
    if (!smallest_beside(facts, &smallest)) {
        return 0;
    }
    if (smallest.id == NULL) {
        return 1;
    }
    shortening found = shortening_for(&smallest);
    if (found.window >= CLAUDE_SHORTENING_UNNEEDED) {
        return 1;
    }
    double end = end_of(&found, token_count(environment, CLAUDE_SHORTENING_PERCENT_VARIABLE));
    return add_count(environment, CLAUDE_SHORTENING_VARIABLE, found.window) &&
           (found.percent == 0 || add_count(environment, CLAUDE_SHORTENING_PERCENT_VARIABLE, found.percent)) &&
           (end > found.most ? warn_of_percent(warnings, smallest.id, found.percent)
                             : warn_of_shortening(warnings, smallest.id, end));
}
