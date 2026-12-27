#ifndef ENVIRONMENT_UNHELD_START_H
#define ENVIRONMENT_UNHELD_START_H

#include <stddef.h>

#include "cJSON.h"

/**
 * Whether what the count arguments that follow `cc` start can ask the front door as long as it runs: not a session that
 * goes on in the background, since the front door ends with `cc`, and not sessions nothing can be handed to. 0 with
 * *refusal set, or with it NULL when memory runs out.
 */
int is_start_held(const char *const *arguments, size_t count, cJSON **refusal);

#endif
