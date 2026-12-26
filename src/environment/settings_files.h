#ifndef ENVIRONMENT_SETTINGS_FILES_H
#define ENVIRONMENT_SETTINGS_FILES_H

#include "cJSON.h"

/**
 * The paths of the settings files whose `env` Claude Code, started in folder, sets over the variables it is started with,
 * whether they are there or not: the user's, the project's and the user's own for the project. An array freed by the
 * caller; NULL when memory runs out.
 *
 * With reads_repository also the last one at the root of the git repository folder is in, that of the main checkout for a
 * worktree, where Claude Code keeps it but on Windows. What an organization manages is not among them.
 */
cJSON *claude_settings_files(const cJSON *environment, const char *folder, int reads_repository);

#endif
