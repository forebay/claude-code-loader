#ifndef TEMPORARY_FOLDER_H
#define TEMPORARY_FOLDER_H

#include "cJSON.h"

/**
 * The folder Claude Code, started in environment, keeps its own passing files in, freed by the caller; NULL when memory
 * runs out.
 *
 * @implNote Measured with Claude Code 2.1.358 on Windows and Linux; that a Mac goes by `/tmp` whatever TMPDIR says is by
 * https://code.claude.com/docs/en/env-vars.
 */
char *claude_temporary_folder(const cJSON *environment);

#endif
