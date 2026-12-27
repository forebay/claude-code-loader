#ifndef ENVIRONMENT_SETTINGS_RULES_H
#define ENVIRONMENT_SETTINGS_RULES_H

#include "cJSON.h"

/**
 * Has the permission rules of settings that begin with one slash mean the same from any folder: Claude Code reads such a
 * path from the folder of the file it stands in, here that of given, the value of `--settings` in the folder a launch began
 * in. JSON in place of a file is left as it is, having no folder. 0 when memory runs out.
 */
int write_out_rules(cJSON *settings, const char *folder, const char *given);

#endif
