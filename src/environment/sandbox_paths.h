#ifndef ENVIRONMENT_SANDBOX_PATHS_H
#define ENVIRONMENT_SANDBOX_PATHS_H

#include "cJSON.h"

/**
 * Has the relative paths in the sandbox of settings mean the same from any file: Claude Code reads such a path from the
 * folder of the file it stands in, so far folder. 0 when memory runs out.
 *
 * @implNote Measured with Claude Code 2.1.358 on Linux, with `./` and without; the documentation tells of the user's and
 * the project's file alone.
 */
int write_out_sandbox_paths(cJSON *settings, const char *folder);

#endif
