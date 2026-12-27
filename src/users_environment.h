#ifndef USERS_ENVIRONMENT_H
#define USERS_ENVIRONMENT_H

#include "cJSON.h"

/** @file What the user has in their environment, also inside a session, and what a launch notes for that. */

/**
 * environment as the user has it, freed by the caller; NULL when memory runs out: as layers_users_environment answers it
 * (layers.h), and without the header a launch around this one added (environment/own_header.h).
 */
cJSON *users_environment(const cJSON *environment);

/**
 * Adds to environment the note users_environment of a launch inside this one goes by (layers_add_note), against users, what
 * the user has; 0 when memory runs out. No login, header or proxy stands in it, neither the user's nor one of the settings,
 * so a launch inside finds those as Claude Code was given them, and an address of the user's own is noted as none.
 *
 * @implNote Every program in the session can read the note, also where Claude Code keeps the variable itself from it. An
 * address may have a key in its path, and a proxy a password.
 */
int add_note_without_secrets(cJSON *environment, const cJSON *users);

#endif
