#ifndef SETTLED_LOGIN_H
#define SETTLED_LOGIN_H

#include "cJSON.h"
#include "environment/session.h"

/**
 * Whether Claude Code, started for session with layers of settings over it (claude_settings_layers), has a login of its
 * own: one own_login.h finds or a helper that gives a key. What the pages of the models and of auto mode are told as
 * `has_own_login`. Sets *is_out_of_memory to 1 when memory runs out.
 */
int is_own_login_settled(const claude_session *session, const cJSON *layers, const char *placeholder, int *is_out_of_memory);

#endif
