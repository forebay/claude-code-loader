#ifndef ENVIRONMENT_EMPTIED_TOKEN_H
#define ENVIRONMENT_EMPTIED_TOKEN_H

#include "cJSON.h"

/**
 * Whether Claude Code can sign in although layers (settings_layers.h) may empty its token: with another login, unless
 * is_without_login, it can, and lines then tells the user which settings do so. 0 with *refusal set, naming them, when it
 * has none, since they take the front door's placeholder from it too, and with it NULL when memory runs out.
 */
int is_token_or_login_left(const cJSON *layers, int is_without_login, int is_bare, cJSON *lines, cJSON **refusal);

#endif
