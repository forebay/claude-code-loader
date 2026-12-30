#ifndef ENVIRONMENT_UNHELD_START_H
#define ENVIRONMENT_UNHELD_START_H

#include <stddef.h>

#include "cJSON.h"

/** What the user is told of work that the count arguments that follow `cc` have done elsewhere, NULL when they do not. */
const char *told_elsewhere(const char *const *arguments, size_t count);

/**
 * Whether what they start has nothing to ask the front door, since it sends no prompt or sends it elsewhere. It is started
 * as typed, with what the user has and nothing of this program's.
 *
 * @implNote By https://code.claude.com/docs/en/authentication, read on 2026-12-27, a token in the environment goes before
 * the sign-in at claude.ai, which is what work at Anthropic asks for: the placeholder would keep it from starting.
 */
int is_left_to_claude(const char *const *arguments, size_t count);

/**
 * Whether what they start can ask the front door as long as it runs: not a session that goes on in the background, since
 * the front door ends with `cc`. 0 with *refusal set, or with it NULL when memory runs out.
 */
int is_start_held(const char *const *arguments, size_t count, cJSON **refusal);

#endif
