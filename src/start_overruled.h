#ifndef START_OVERRULED_H
#define START_OVERRULED_H

#include "cJSON.h"

/**
 * What a session starts with in place of what the user's own settings.json says (start_settings.h), once layers, of
 * claude_settings_layers, are set over it: {model, mode}, each null where the user's file is not overruled, and else
 * {value, variable, file, isManaged, isOff}. `value` is what holds, `file` the path of what sets it, null for the
 * environment, `variable` the name of the variable that does, null for a setting, and `isManaged` whether an organization
 * did, whose file the user is not told. With `isOff` nothing starts in the mode `value`, though it is what the settings
 * come to, since `file` switches it off. A model an organization manages counts with has_own_login alone. NULL when memory
 * runs out.
 *
 * @implNote By the documentation of Claude Code, read on 2026-12-27 and not measured: which of them wins, that a project's
 * files cannot set the modes that ask nobody, and the two switches. What becomes of a session whose mode is off is not said there.
 */
cJSON *start_overruled(const cJSON *environment, const cJSON *layers, int has_own_login);

#endif
