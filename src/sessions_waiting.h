#ifndef SESSIONS_WAITING_H
#define SESSIONS_WAITING_H

#include <stdint.h>

#include "cJSON.h"

/**
 * @file The sessions on their way into the record (sessions_seen.h): each a file of its own beside it, written before a hook
 * waits for anything, which whoever holds the record next takes in. So no hook waits for another, and none is lost.
 */

/** Leaves session, as the record has it, in folder; one that cannot be written is lost. */
void leave_session(const char *folder, const cJSON *session, int64_t seen_at);

/**
 * Those left in folder, {name of the file: the session}, the oldest first and null for one that is damaged, too large or
 * without a time. What is no file or cannot be read right now is left out, as whoever took it in may be removing it. NULL when
 * memory runs out.
 */
cJSON *waiting_sessions(const char *folder);

/** Removes the files of `waiting`, once the record that holds them is written. */
void remove_waiting(const char *folder, const cJSON *waiting);

/** Whether name is a file a hook that was ended was still writing long before now, or by a clock that was wrong. */
int is_abandoned_waiting(const char *name, int64_t now);

#endif
