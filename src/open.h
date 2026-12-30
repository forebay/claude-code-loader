#ifndef OPEN_H
#define OPEN_H

#include "program/program.h"

/** The word the commands of an install start this program with, ahead of what the user typed. */
#define OPEN_WORD "open"

/**
 * Does what the user typed behind a command of program: the words after `loader` are the loader's, and any others start
 * Claude Code, those behind a first `--` whatever they are; the exit code.
 */
int claude_open(spisor_program *program, int count, char **words);

#endif
