#ifndef ENVIRONMENT_SETTLED_START_H
#define ENVIRONMENT_SETTLED_START_H

#include "cJSON.h"
#include "environment/session.h"

/** What the user's settings make of a start before anybody is asked. */
typedef struct settled_start {
    /** environment_with_logins_of. */
    cJSON *variables;
    int is_bare;
    /** environment_through; NULL while the front door of the session is not known. */
    cJSON *through;
    /** is_handed_placeholder of that. */
    int is_placeholder;
} settled_start;

/**
 * Settles what layers (settings_layers.h) make of session, ended with settled_start_end either way: 0 with *refusal set where
 * they lead past the front door, or with it NULL when memory runs out. A line of what they take from it is added to lines.
 */
int settled_start_init(settled_start *start, const claude_session *session, const cJSON *layers, cJSON *lines, cJSON **refusal);

void settled_start_end(settled_start *start);

#endif
