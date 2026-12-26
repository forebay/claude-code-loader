#ifndef RUN_CLAUDE_H
#define RUN_CLAUDE_H

#include "cJSON.h"
#include "cli/child.h"

/**
 * Runs Claude Code at binary with arguments under environment to its end, as cli_run_child does.
 *
 * @implNote npm puts a batch file on the PATH of Windows. The program it names is started itself, since the command shell
 * cuts an argument at a line break and runs what stands behind an &.
 */
int run_claude(const char *binary, const cJSON *arguments, const cJSON *environment, const cli_child_watch *watch,
               int *exit_code, cJSON **refusal);

#endif
