#ifndef LAUNCH_H
#define LAUNCH_H

#include "program/program.h"

/**
 * Starts Claude Code with the count arguments behind the front door of program's session and waits for its end: the code
 * it exits with, or that of a refusal or a stop, after which nothing was started.
 */
int claude_launch(spisor_program *program, int count, char **arguments);

#endif
