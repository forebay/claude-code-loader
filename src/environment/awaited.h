#ifndef ENVIRONMENT_AWAITED_H
#define ENVIRONMENT_AWAITED_H

#include "cJSON.h"
#include "environment/variables.h"

/** @file What a launch makes of the providers that are not in its session yet but may still join it. */

/**
 * Has the session's limits count what the awaited providers offered at earlier starts, else says that a size is assumed
 * for it, in *models; nothing for a session awaiting none or whose limits are the user's map's. 0 when memory runs out.
 */
int count_awaited_models(const model_sizes *sizes, session_models *models);

/**
 * Tells in warnings, ahead of the others, how a session that awaits providers decides its tiers and with which window,
 * the one environment holds; 0 when memory runs out.
 */
int warn_of_awaited(const cJSON *environment, const cJSON *standard, const session_facts *facts, cJSON *warnings);

#endif
