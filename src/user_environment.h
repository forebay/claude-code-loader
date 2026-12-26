#ifndef USER_ENVIRONMENT_H
#define USER_ENVIRONMENT_H

#include <stddef.h>

#include "cJSON.h"
#include "runtime/environment.h"

#if defined(_WIN32)
#define IS_WINDOWS 1
#else
#define IS_WINDOWS 0
#endif

/**
 * What environment, an object of strings, holds under name, NULL for nothing. Windows takes the name in any case, as its
 * programs do.
 */
const char *environment_value(const cJSON *environment, const char *name);

/** Has environment hold value under name in place of what it held; 0 when memory runs out. */
int set_environment_value(cJSON *environment, const char *name, const char *value);

/** Whether environment holds name at all, an empty value too. */
int environment_holds(const cJSON *environment, const char *name);

/** environment_value, an empty one counting as none. */
const char *environment_filled_value(const cJSON *environment, const char *name);

/** The folder of the user, NULL when environment does not name it. */
const char *environment_user_home(const cJSON *environment);

/** environment as a service of the runtime takes it, borrowing its texts; freed, NULL when memory runs out. */
runtime_variable *environment_variables(const cJSON *environment, size_t *count);

#endif
