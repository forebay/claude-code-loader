#ifndef ENVIRONMENT_LINES_H
#define ENVIRONMENT_LINES_H

#include <stddef.h>

#include "cJSON.h"

/** Adds the line the parts make to lines, an array of texts for the user; 0 when memory runs out. */
int add_line(cJSON *lines, const char *const *parts, size_t count);

/** add_line ahead of the others, since what is noted of them all is cut at the end. */
int add_first_line(cJSON *lines, const char *const *parts, size_t count);

#endif
