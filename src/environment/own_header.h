#ifndef ENVIRONMENT_OWN_HEADER_H
#define ENVIRONMENT_OWN_HEADER_H

#include "cJSON.h"

/**
 * @file The header Claude Code sends with every request, which tells the front door the address this launch let the user's
 * own login through for. The front door reads its `upstream` when it starts, so one that another window started may send to
 * another address, and then keeps the request back.
 */

/**
 * Whether what tell_upstream adds is what Claude Code goes by: not where one of layers (settings_layers.h) sets the headers,
 * which replaces ours. 0 with *refusal set, naming the settings and the way out, or with it NULL when memory runs out.
 */
int is_header_left_to_us(const cJSON *layers, cJSON **refusal);

/**
 * Adds the header for upstream to those environment has Claude Code send, in place of one an outer launch left; nothing for
 * NULL. 0 when memory runs out.
 */
int tell_upstream(cJSON *environment, const char *upstream);

/** Sets *upstream to what tell_upstream told in environment, freed, NULL for nothing; 0 when memory runs out. */
int find_told_upstream(const cJSON *environment, char **upstream);

/** Takes what tell_upstream added out of environment again, and the variable with it where no other header is left; 0 when memory runs out. */
int forget_upstream(cJSON *environment);

#endif
