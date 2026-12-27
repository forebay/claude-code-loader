#ifndef ENVIRONMENT_EMPTIED_TOKEN_H
#define ENVIRONMENT_EMPTIED_TOKEN_H

#include "cJSON.h"

/**
 * Whether Claude Code can sign in although layers (settings_layers.h) may empty its token: with another login it can, and
 * lines then tells the user which settings do so. is_without_login, it goes by the front door's placeholder whatever the
 * user's settings say (CLAUDE_HOST_VARIABLE), but 0 with *refusal set when an organization empties it, which is not measured,
 * and with it NULL when memory runs out.
 */
int is_token_or_login_left(const cJSON *layers, int is_without_login, int is_bare, cJSON *lines, cJSON **refusal);

#endif
