#ifndef ENVIRONMENT_ADDRESS_H
#define ENVIRONMENT_ADDRESS_H

#include "cJSON.h"

/** The front door a session reached: the address it answers at, which may hold a secret and is never shown, and the whole
 * value of its setting for what Claude Code signs in with. */
typedef struct front_door {
    const char *asked_address;
    const char *authorization;
} front_door;

/** What Claude Code signs in with once its settings are read (settings_layers.h): its variables, whether a helper gives it
 * a key, which it then sends beside any token, and whether it is in bare mode (own_login.h). */
typedef struct settled_logins {
    const cJSON *variables;
    int has_key_helper;
    int is_bare;
} settled_logins;

/** Whether logins, or in bare mode what counts there, are a login of the user's own. Sets *is_out_of_memory as own_login.h. */
int has_settled_login(const settled_logins *logins, const char *placeholder, int is_on_mac, int *is_out_of_memory);

/** A copy of base with every variable of over set in place of one of the same name; NULL when memory runs out. */
cJSON *environment_with(const cJSON *base, const cJSON *over);

/**
 * environment with the front door under the names Claude Code reads: its address, and what follows the `Bearer ` of its
 * authorization, unless Claude Code has a login of its own (own_login.h) or a key helper in logins, and then
 * sends its own through the front door.
 * Freed by the caller; NULL with *refusal set when the authorization holds no token Claude Code can send, naming the
 * setting and its form, or with it NULL when memory runs out.
 */
cJSON *environment_through(const cJSON *environment, const settled_logins *logins, const front_door *door,
                           int is_on_mac, cJSON **refusal);

/**
 * Whether environment, one environment_through answered for door, has Claude Code sign in with the front door's token.
 *
 * @implNote Read from what was decided and not decided once more, so the two never disagree.
 */
int is_handed_placeholder(const cJSON *environment, const front_door *door);

#endif
