#ifndef ENVIRONMENT_ADDRESS_H
#define ENVIRONMENT_ADDRESS_H

#include "cJSON.h"

/** The front door a session reached: the address it answers at, which may hold a secret and is never shown, and the whole
 * value of its setting for what Claude Code signs in with. */
typedef struct front_door {
    const char *asked_address;
    const char *authorization;
} front_door;

/** A copy of base with every variable of over set in place of one of the same name; NULL when memory runs out. */
cJSON *environment_with(const cJSON *base, const cJSON *over);

/**
 * environment with the front door under the names Claude Code reads: its address, and what follows the `Bearer ` of its
 * authorization, unless Claude Code has a login of its own (own_login.h) in logins, which is environment as its settings
 * leave it (settings_layers.h), and then sends its own through the front door.
 * Freed by the caller; NULL with *refusal set when the authorization holds no token Claude Code can send, naming the
 * setting and its form, or with it NULL when memory runs out.
 */
cJSON *environment_through(const cJSON *environment, const cJSON *logins, const front_door *door, int is_on_mac,
                           cJSON **refusal);

/**
 * Whether environment, one environment_through answered for door, has Claude Code sign in with the front door's token.
 *
 * @implNote Read from what was decided and not decided once more, so the two never disagree.
 */
int is_handed_placeholder(const cJSON *environment, const front_door *door);

#endif
