#ifndef ENVIRONMENT_OWN_ENVIRONMENT_H
#define ENVIRONMENT_OWN_ENVIRONMENT_H

#include "cJSON.h"
#include "environment/address.h"

/**
 * environment without the address and the token a `cc` around this one gave it (environment_through), which are not the
 * user's: Claude Code would call that token a login of theirs. Freed by the caller; NULL when memory runs out.
 */
cJSON *users_own_environment(const cJSON *environment, const front_door *door);

#endif
