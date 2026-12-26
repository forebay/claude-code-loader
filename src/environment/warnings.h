#ifndef ENVIRONMENT_WARNINGS_H
#define ENVIRONMENT_WARNINGS_H

#include "cJSON.h"
#include "environment/providers.h"

/**
 * Tells in warnings, ahead of the others, for which plugins prompts are refused, those enabled and not installed or else
 * those installed only after the session began; and else, unless a model is mapped, which providers were enabled after a
 * session began that has none, so that what the user sends goes to the application's own service. 0 when memory runs out.
 */
int warn_of_vendor(const cJSON *standard, const char *loader_id, const session_providers *providers, int is_mapped,
                   cJSON *warnings);

/**
 * Tells in warnings, ahead of the others, that the application of standard, which has no login of its own, has none of the
 * slots in `own_login` answered by it; nothing for no slot. 0 when memory runs out.
 */
int warn_of_missing_login(const cJSON *standard, const cJSON *own_login, cJSON *warnings);

#endif
