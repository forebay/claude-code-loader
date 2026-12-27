#ifndef ENVIRONMENT_UNCOUNTED_SETTINGS_H
#define ENVIRONMENT_UNCOUNTED_SETTINGS_H

#include "cJSON.h"
#include "environment/session.h"
#include "environment/settled_start.h"

/**
 * What of the user's settings does not count once `cc` starts Claude Code for session: an array of {name, file,
 * instead, isManaged}, the user's environment first and the settings that win last: `name` is the variable or setting, `file` what
 * the user is told it stands in, `instead` what holds, a few words to stand behind a colon, and `isManaged` whether an
 * organization set it. No value of the user's is in it. NULL with *refusal set, as
 * settled_start_init, when nothing would be started with these settings, `isManaged` true in it where an organization's are
 * why; with it NULL when memory runs out.
 *
 * It starts nothing and asks nobody. Of a session whose front door and upstream are NULL, as before a start, it leaves out
 * what depends on them.
 */
cJSON *uncounted_settings(const claude_session *session, const cJSON *layers, cJSON **refusal);

/** uncounted_settings of a start that is settled; NULL when memory runs out. */
cJSON *uncounted_by(const settled_start *start, const cJSON *environment, const cJSON *layers);

/** Adds a line to lines for each of uncounted; 0 when memory runs out. */
int tell_uncounted(const cJSON *uncounted, cJSON *lines);

#endif
