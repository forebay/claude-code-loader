#ifndef ENVIRONMENT_VARIABLES_H
#define ENVIRONMENT_VARIABLES_H

#include "cJSON.h"
#include "environment/tiers.h"
#include "environment/window.h"

/**
 * What a launch knows of its session: the models that can answer it, whose smallest sets its limits, their sizes, the
 * front door's `address` as the user is told it, NULL when no limit is to be set, whether a provider serves the session, the
 * loader's settings, and whether Claude Code signs in with the front door's token, having no login of its own.
 */
typedef struct session_facts {
    const session_models *models;
    model_sizes sizes;
    const char *address;
    int has_provider;
    const cJSON *settings;
    int is_handed_placeholder;
} session_facts;

/**
 * Adds to `environment`, which Claude Code is about to start with, what such a session needs, each only when the
 * environment holds none of its name, so the user's own always stands:
 *
 * - with a model mapped, the tier Claude Code starts on, and, when a provider serves the session, the smallest window of
 *   the mapped models (smallest_window). A small window, the user's own included, also shortens the replies, never over the
 *   model's own output limit, unless a slot of the map holds the user's own login. A model too small to use is named in
 *   `warnings`, as is one the user did not map that is smaller than what else answers the session, with where to choose;
 * - when a provider serves the session, the switches for Claude Code's feedback, error reports and telemetry, unless the
 *   loader's setting `variables.<name>` is false; without that setting telemetry is left to a user with a login of their own.
 *
 * A session with neither gets nothing. A line for the user goes into `warnings`; 0 when memory runs out.
 */
int add_session_variables(cJSON *environment, const session_facts *facts, cJSON *warnings);

/** The count of tokens environment holds under name, in thousands with a k and in millions with an m; 0 for no such count. */
double token_count(const cJSON *environment, const char *name);

#endif
