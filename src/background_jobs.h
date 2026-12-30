#ifndef BACKGROUND_JOBS_H
#define BACKGROUND_JOBS_H

#include "cJSON.h"

/**
 * Finds the folder Claude Code, started in environment, keeps its background sessions in, freed by the caller; NULL when no
 * folder is the user's. 0 when memory runs out.
 */
int find_background_jobs(const cJSON *environment, char **folder);

/**
 * Whether what a background session in the folder at jobs is started with again names text, so that it cannot go on without
 * what is called so. 1 as well when that cannot be told.
 *
 * @implNote Measured with Claude Code 2.1.358 on Windows: `state.json` of a session names the file of its `--settings`, and
 * without that file the session ends before it asks anybody. The vendor calls that file no stable interface, so it is
 * searched as text.
 */
int is_named_by_job(const char *jobs, const char *text);

/**
 * What the background sessions in the folder at jobs are started with again, each as text, that Claude Code finds under
 * called: the begin of an id, a name in any case, or CLAUDE_EVERY_JOB_ARGUMENT. A list freed by the caller, NULL when memory
 * runs out; one that cannot be read is left out.
 */
cJSON *background_jobs_called(const char *jobs, const char *called);

#endif
