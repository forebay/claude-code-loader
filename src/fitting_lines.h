#ifndef FITTING_LINES_H
#define FITTING_LINES_H

#include "cJSON.h"

/** More bytes than one hook shows, and far below what a system lets one variable hold: 32,767 characters on Windows. */
#define FITTING_LINES_BYTES 16000
#define FITTING_LINES_MORE "There is more, which is shown again when Claude Code ends."

/**
 * lines, an array of texts, as JSON of at most FITTING_LINES_BYTES bytes: whole texts from the first on, and
 * FITTING_LINES_MORE in place of those that are too much. Freed with cJSON_free; NULL when memory runs out.
 */
char *fitting_lines(const cJSON *lines);

#endif
