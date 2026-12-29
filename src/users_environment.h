#ifndef USERS_ENVIRONMENT_H
#define USERS_ENVIRONMENT_H

#include "cJSON.h"
#include "layers.h"
#include "program/program.h"

/** @file What the user has in their environment, also inside a session, and what a launch notes for that. */

/** The environment of the user, `found.variables`, and whether they had an address of their own that nobody knows any more. */
typedef struct users_variables {
    layers_environment found;
    int is_address_lost;
} users_variables;

/**
 * environment, what program was started in, as the user has it, for users_environment_end whatever comes back: as layers_users_environment
 * answers it (layers.h), without the header a launch around this one added (environment/own_header.h), and without the front
 * door's address where that launch replaced one of the user's. 0 with *refusal set, or with it NULL when memory runs out.
 */
int users_environment(spisor_program *program, const cJSON *environment, users_variables *users, cJSON **refusal);

void users_environment_end(users_variables *users);

/**
 * Adds to environment the note users_environment of a launch inside this one goes by (layers_add_note). Of a login, the
 * headers, a proxy and an address of the user's own it tells the name alone; 0 as users_environment.
 *
 * @implNote Every program in the session can read the note, also where Claude Code keeps the variable itself from it. An
 * address may have a key in its path, and a proxy a password. The front door's own address is noted whole where the user had
 * none, so that a launch inside knows there is nothing to tell.
 */
int add_note_without_secrets(spisor_program *program, cJSON *environment, const users_variables *users, cJSON **refusal);

/**
 * Tells the user in lines, by name, what a launch around this one changed and this one can neither give back nor sets itself
 * in given, what is handed to Claude Code; nothing where there is nothing. is_token_ours says that the token in given is, or
 * may be, the front door's. 0 when memory runs out.
 */
int tell_users_environment(const users_variables *users, const cJSON *given, int is_token_ours, cJSON *lines);

#endif
