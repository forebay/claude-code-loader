#ifndef HOME_H
#define HOME_H

#include "cJSON.h"
#include "program/program.h"

/**
 * The folder Claude Code keeps its settings in, absolute, freed by the caller: what the user's variables name, then the
 * first of its two folders that is there, else the one it makes itself. NULL with *refusal set when a variable names a
 * relative path or the user's folder is not known, and with it NULL when memory runs out.
 */
char *claude_home(const cJSON *environment, cJSON **refusal);

/**
 * Looks for Claude Code on the PATH program was started with: 1 with *binary its absolute path, freed by the caller, or NULL when
 * it is not there; 0 with *refusal set, or with it NULL when memory runs out.
 */
int claude_find(spisor_program *program, char **binary, cJSON **refusal);

#endif
