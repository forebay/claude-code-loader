#ifndef FIND_CLAUDE_H
#define FIND_CLAUDE_H

#include "cJSON.h"
#include "program/program.h"

#define CLAUDE_HOME_PLACE_COUNT 4

/**
 * Where Claude Code keeps its settings, for spisor_program_find_home: what the user's variables name, then the first of
 * its two folders that is there, else the one it makes itself.
 */
extern const spisor_program_home_place CLAUDE_HOME_PLACES[CLAUDE_HOME_PLACE_COUNT];

/**
 * Looks for Claude Code on the PATH program was started with, then where the vendor's installer puts it: 1 with *binary
 * its absolute path, freed by the caller, or NULL when it is not there; 0 with *refusal set, or with it NULL when memory runs out.
 */
int claude_find(spisor_program *program, char **binary, cJSON **refusal);

#endif
