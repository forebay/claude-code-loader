#ifndef ENVIRONMENT_INNER_CLAUDE_H
#define ENVIRONMENT_INNER_CLAUDE_H

#include "cJSON.h"

/** Whether a hook in settings, NULL for none, starts Claude Code by its own name. */
int starts_claude_in_hook(const cJSON *settings);

/**
 * Tells the user in lines of each of layers (settings_layers.h) with such a hook that it is to start this program instead,
 * since Claude Code gets no token inside a session started with CLAUDE_HOST_VARIABLE; 0 when memory runs out.
 */
int warn_of_inner_claude(const cJSON *layers, cJSON *lines);

#endif
