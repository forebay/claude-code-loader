#ifndef ENVIRONMENT_NO_FRONT_DOOR_H
#define ENVIRONMENT_NO_FRONT_DOOR_H

#include "cJSON.h"
#include "environment/session.h"

/** Whether session has a front door Claude Code can be sent to. */
int has_front_door(const claude_session *session);

/** Why has_front_door says no: which part is missing, and what to do; NULL when memory runs out. */
cJSON *no_front_door_refusal(const claude_session *session);

#endif
