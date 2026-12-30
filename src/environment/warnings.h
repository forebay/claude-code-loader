#ifndef ENVIRONMENT_WARNINGS_H
#define ENVIRONMENT_WARNINGS_H

#include "cJSON.h"
#include "environment/providers.h"

/**
 * Tells in warnings, ahead of the others, for which plugins prompts are refused in a session with a mapped model: those
 * enabled and not installed, or else those installed only after the session began. 0 when memory runs out.
 */
int warn_of_vendor(const char *loader_id, const session_providers *providers, cJSON *warnings);

/**
 * Tells in warnings, ahead of the others, that Claude Code, which has no login of its own, answers none of the slots in
 * `own_login`, or goes by none of them in bare mode; nothing for no slot. 0 when memory runs out.
 */
int warn_of_missing_login(const cJSON *own_login, int is_bare, cJSON *warnings);

#endif
