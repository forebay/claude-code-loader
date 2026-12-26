#ifndef ENVIRONMENT_OTHER_SERVICE_H
#define ENVIRONMENT_OTHER_SERVICE_H

#include "cJSON.h"
#include "environment/session.h"

/**
 * Whether no variable has Claude Code ask another service than that at ANTHROPIC_BASE_URL, which it then does not look at:
 * neither one of the user's nor one in the `env` of layers (settings_layers.h), each of which counts, also where another's
 * would win. 0 with *refusal set, naming the variable and the way out, or with it NULL when memory runs out.
 */
int is_service_left_to_us(const claude_session *session, const cJSON *layers, cJSON **refusal);

#endif
