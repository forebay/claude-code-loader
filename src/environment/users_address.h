#ifndef ENVIRONMENT_USERS_ADDRESS_H
#define ENVIRONMENT_USERS_ADDRESS_H

#include "cJSON.h"
#include "environment/session.h"

/**
 * Whether no address of the user's keeps Claude Code from being started with the front door's; 0 with *refusal set,
 * telling the address (address_text.h) and the ways out, or with it NULL when memory runs out.
 *
 * One in the user's variables is refused unless it is where the front door passes requests on to, or the front door
 * itself, as an outer launch leaves it: a token the user gave for that address would go to another. One in the `env` of
 * layers (settings_layers.h) is refused whatever it is, since Claude Code goes by it and past the front door.
 *
 * The user's variable is left alone while the address of session is not known, which it is compared with.
 *
 * @implNote Each layer's counts, also where another's would win: a project's are read only once the user trusts it.
 */
int is_address_left_to_us(const claude_session *session, const cJSON *layers, cJSON **refusal);

#endif
