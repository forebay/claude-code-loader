#ifndef ENVIRONMENT_VARIABLE_NAMES_H
#define ENVIRONMENT_VARIABLE_NAMES_H

#include "cJSON.h"

/** Whether name and expected are one variable, on Windows in any case. */
int is_variable(const char *name, const char *expected);

/** Whether name is a variable that begins with prefix, on Windows in any case. */
int is_variable_with(const char *name, const char *prefix);

/** Takes each spelling of name that is one variable out of variables. */
void forget_variable(cJSON *variables, const char *name);

#endif
