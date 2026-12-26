#ifndef REGISTER_H
#define REGISTER_H

#include "program/program.h"

/**
 * Registers program with its home, its commands and its entry in Claude Code, or tells the install that Claude Code is
 * not there; 0 with *refusal set, or with it NULL when memory runs out.
 */
int claude_register(spisor_program *program, cJSON **refusal);

#endif
