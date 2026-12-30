#ifndef ENVIRONMENT_SESSION_SETTINGS_H
#define ENVIRONMENT_SESSION_SETTINGS_H

#include "cJSON.h"
#include "environment/session.h"

/**
 * Has environment hold every variable session_settings settles, empty where it has none, so that what compares it with the
 * user's finds all of them; 0 when memory runs out.
 */
int settle_environment(cJSON *environment);

/**
 * The settings Claude Code, started with environment, is handed with `--settings`: given, what the user's own `--settings`
 * holds, NULL for none, and in its `env` the address, the switches of other services, what a proxy is not asked for and the
 * headers as environment has them, each emptied where it has none, and every variable of ours. Freed by the caller; NULL with
 * *refusal set when whether session has such an argument cannot be told, and with it NULL when memory runs out.
 *
 * @implNote Measured with Claude Code 2.1.358 on Windows: `--settings` wins over its state file and every settings file, also
 * one written while it runs, but for what an organization manages; the last one alone counts; and an emptied switch is off
 * where another file or a variable turned it on. Its rules for a path that begins with one slash are read from the folder of
 * the file, so those of given are written out.
 */
cJSON *session_settings(const claude_session *session, const cJSON *given, const cJSON *environment, const cJSON *ours,
                        cJSON **refusal);

#endif
