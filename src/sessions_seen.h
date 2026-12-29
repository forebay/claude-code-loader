#ifndef SESSIONS_SEEN_H
#define SESSIONS_SEEN_H

#include <stdint.h>

#include "cJSON.h"

/**
 * @file Our own record of the sessions Claude Code started, the newest 200, in one file of the folder it is given, and those
 * that wait to be taken in (sessions_waiting.h).
 */

/**
 * The sessions recorded in folder, an array of {id, folder, seenAt, model, title}, the last started first. `seenAt` is
 * in milliseconds since 1970, `model` and `title` are null when Claude Code never told them, and it tells a title only
 * when the user gave one. Empty for no record; NULL with *refusal set when it cannot be read or is damaged,
 * which is one that is no JSON or no list, and with it NULL when memory runs out.
 */
cJSON *sessions_seen(const char *folder, cJSON **refusal);

/**
 * Puts the session `told`, what Claude Code hands a hook of a session's start, first in the record in folder, as seen
 * at `seen_at`. A damaged record is begun anew. The session is left beside the record first (sessions_waiting.h), and stays
 * there when another process holds the record or it cannot be renewed: Claude Code waits for this, so it may be ended at any
 * moment. Nothing else Claude Code tells is kept.
 */
void see_session(const char *folder, const cJSON *told, int64_t seen_at);

#endif
