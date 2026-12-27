#ifndef TOLD_AT_LAUNCH_H
#define TOLD_AT_LAUNCH_H

#include "cJSON.h"

/**
 * What the hook of a session's start answers to have Claude Code show the lines of told_lines.h that environment holds, as
 * JSON, freed by the caller; NULL when there are none, when they cannot be read and when memory runs out. What cannot be
 * seen in a line stands there as its number (visible_text.h). Of more than Claude Code shows of a hook, the lines at the end
 * are left out and counted, and a line that is long by itself is cut.
 *
 * @implNote A Claude Code started by itself inside the session has them too. They hold for it as well, since it goes by the
 * session's other variables.
 */
char *told_at_launch(const cJSON *environment);

#endif
