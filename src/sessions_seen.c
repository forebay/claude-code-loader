#include "sessions_seen.h"

#include <string.h>

#include "cli/refusal.h"
#include "folder_names.h"
#include "now.h"
#include "path_in.h"
#include "said.h"
#include "sessions_waiting.h"
#include "spisor/allocation.h"
#include "spisor/file.h"
#include "spisor/json_file.h"
#include "spisor/json_write.h"
#include "spisor/lock.h"
#include "text.h"

#define RECORD_FILE "sessions.json"
#define UNFINISHED_BEGIN RECORD_FILE "."
#define UNFINISHED_END ".tmp"
#define UNFINISHED_NUMBER_LENGTH 16
#define LOCK_FILE "sessions.lock"
#define MOST_SESSIONS 200

typedef enum record_state { RECORD_READ, RECORD_DAMAGED, RECORD_UNREADABLE, RECORD_OUT_OF_MEMORY } record_state;

/** The state of a record that gave no text, with what reading it came to. */
static record_state state_without_text(const char *path, spisor_read_outcome outcome) {
    spisor_file_presence presence = outcome == SPISOR_READ_OUT_OF_MEMORY ? SPISOR_FILE_OUT_OF_MEMORY : spisor_probe_file(path);
    return presence == SPISOR_FILE_OUT_OF_MEMORY ? RECORD_OUT_OF_MEMORY
           : presence == SPISOR_FILE_MISSING     ? RECORD_READ
                                                 : RECORD_UNREADABLE;
}

/** Reads the list that stands in the record of folder into *record, NULL for none and for one that is damaged. */
static record_state read_record(const char *folder, cJSON **record) {
    char *path = path_in(folder, RECORD_FILE);
    size_t length = 0;
    spisor_read_outcome outcome = SPISOR_READ_OUT_OF_MEMORY;
    spisor_json_file_state state = SPISOR_JSON_FILE_ABSENT;
    uint8_t *bytes = path == NULL ? NULL : spisor_read_file_reporting(path, &length, &outcome);
    record_state read = outcome == SPISOR_READ_DONE ? RECORD_READ : state_without_text(path, outcome);
    *record = bytes == NULL ? NULL : spisor_parse_json_text(bytes, length, &state);
    spisor_memory_release(bytes);
    spisor_memory_release(path);
    if (state == SPISOR_JSON_FILE_OUT_OF_MEMORY || outcome != SPISOR_READ_DONE || cJSON_IsArray(*record)) {
        return state == SPISOR_JSON_FILE_OUT_OF_MEMORY ? RECORD_OUT_OF_MEMORY : read;
    }
    cJSON_Delete(*record);
    *record = NULL;
    return RECORD_DAMAGED;
}

static const char *filled_member(const cJSON *object, const char *name) {
    return filled_text(json_text(object, name));
}

static cJSON *recorded_session(const cJSON *kept) {
    cJSON *session = cJSON_CreateObject();
    return whole_or_nothing(session, session != NULL && add_text_or_null(session, "id", kept, "id") &&
                                         add_text_or_null(session, "folder", kept, "folder") &&
                                         add_number_or_null(session, "seenAt", kept, "seenAt") &&
                                         add_text_or_null(session, "model", kept, "model") &&
                                         add_text_or_null(session, "title", kept, "title"));
}

/** Adds the sessions of record to sessions, up to the most kept; 0 when memory runs out. */
static int add_recorded(cJSON *sessions, const cJSON *record) {
    int count = cJSON_GetArraySize(sessions);
    const cJSON *kept;
    cJSON_ArrayForEach(kept, items_of(record)) {
        if (count < MOST_SESSIONS && filled_member(kept, "id") != NULL) {
            if (!add_list_item(sessions, recorded_session(kept))) {
                return 0;
            }
            count++;
        }
    }
    return 1;
}

static cJSON *unreadable_refusal(void) {
    static const char *const UNREADABLE = "the record of your earlier sessions cannot be read";
    return cli_refusal(&UNREADABLE, 1, "look whether another program holds it");
}

static cJSON *damaged_refusal(void) {
    static const char *const DAMAGED = "the record of your earlier sessions is damaged";
    return cli_refusal(&DAMAGED, 1, "the next session that starts begins it anew");
}

static cJSON *recorded_as(const cJSON *sessions, const char *id) {
    cJSON *kept;
    cJSON_ArrayForEach(kept, sessions) {
        const char *other = json_text(kept, "id");
        if (other != NULL && strcmp(other, id) == 0) {
            return kept;
        }
    }
    return NULL;
}

/** Adds what newer says under name, and what the record already says there when it does not. */
static int add_newest(cJSON *session, const char *name, const cJSON *newer, const cJSON *kept) {
    return add_text_or_null(session, name, filled_member(newer, name) != NULL ? newer : kept, name);
}

/** @implNote Claude Code tells the model of a new session only, so one taken up again keeps the model it had. */
static cJSON *renewed_session(const cJSON *newer, const cJSON *kept) {
    cJSON *session = cJSON_CreateObject();
    return whole_or_nothing(session, session != NULL && add_text_or_null(session, "id", newer, "id") &&
                                         add_newest(session, "folder", newer, kept) &&
                                         add_number_or_null(session, "seenAt", newer, "seenAt") &&
                                         add_newest(session, "model", newer, kept) &&
                                         add_newest(session, "title", newer, kept));
}

/** The session Claude Code told a hook of, as the record has it. */
static cJSON *told_session(const cJSON *told, int64_t seen_at) {
    cJSON *session = cJSON_CreateObject();
    return whole_or_nothing(session, session != NULL && add_text_or_null(session, "id", told, "session_id") &&
                                         add_text_or_null(session, "folder", told, "cwd") &&
                                         cJSON_AddNumberToObject(session, "seenAt", (double)seen_at) != NULL &&
                                         add_text_or_null(session, "model", told, "model") &&
                                         add_text_or_null(session, "title", told, "session_title"));
}

static double when_seen(const cJSON *session) {
    const cJSON *seen_at = cJSON_GetObjectItemCaseSensitive(session, "seenAt");
    return cJSON_IsNumber(seen_at) ? seen_at->valuedouble : 0;
}

/** Where a session seen at `seen_at` stands in sessions, the last started first. */
static int place_of(const cJSON *sessions, double seen_at) {
    int place = 0;
    const cJSON *other;
    cJSON_ArrayForEach(other, sessions) {
        if (when_seen(other) <= seen_at) {
            break;
        }
        place++;
    }
    return place;
}

/** Puts session in its place among sessions, as one with that of its id there, up to the most kept; 0 when memory runs out. */
static int put_session(cJSON *sessions, const cJSON *session) {
    cJSON *kept = recorded_as(sessions, json_text(session, "id"));
    int is_older = when_seen(kept) > when_seen(session);
    cJSON *renewed = is_older ? renewed_session(kept, session) : renewed_session(session, kept);
    if (renewed == NULL) {
        return 0;
    }
    if (kept != NULL) {
        cJSON_Delete(cJSON_DetachItemViaPointer(sessions, kept));
    }
    if (!cJSON_InsertItemInArray(sessions, place_of(sessions, when_seen(renewed)), renewed)) {
        cJSON_Delete(renewed);
        return 0;
    }
    cJSON_DeleteItemFromArray(sessions, MOST_SESSIONS);
    return 1;
}

/** Has the sessions seen after `now`, by a clock that was wrong, count as seen at `instead`. */
static void set_back(cJSON *sessions, double now, double instead) {
    cJSON *session;
    cJSON_ArrayForEach(session, sessions) {
        if (when_seen(session) > now) {
            cJSON_SetNumberValue(cJSON_GetObjectItemCaseSensitive(session, "seenAt"), instead);
        }
    }
}

/** When the first of those that wait was seen, `now` for none. */
static double earliest_of(const cJSON *waiting, double now) {
    double earliest = now;
    const cJSON *session;
    cJSON_ArrayForEach(session, waiting) {
        earliest = !cJSON_IsNull(session) && when_seen(session) < earliest ? when_seen(session) : earliest;
    }
    return earliest;
}

/**
 * The sessions of record with those that wait; NULL when memory runs out.
 *
 * @implNote Those the record has ahead of the clock count as seen no later than any that waits, or enough of them would push
 * it out.
 */
static cJSON *with_waiting(const cJSON *record, cJSON *waiting) {
    double now = (double)now_milliseconds();
    cJSON *sessions = cJSON_CreateArray();
    int is_whole = sessions != NULL && add_recorded(sessions, record);
    const cJSON *session;
    set_back(waiting, now, now);
    set_back(sessions, now, earliest_of(waiting, now));
    cJSON_ArrayForEach(session, waiting) {
        is_whole = is_whole && (cJSON_IsNull(session) || put_session(sessions, session));
    }
    return whole_or_nothing(sessions, is_whole);
}

/** @implNote Those that wait are read first: one taken in meanwhile is in the record read after them. */
cJSON *sessions_seen(const char *folder, cJSON **refusal) {
    cJSON *waiting = waiting_sessions(folder);
    cJSON *record = NULL;
    record_state state = read_record(folder, &record);
    cJSON *sessions = state == RECORD_READ && waiting != NULL ? with_waiting(record, waiting) : NULL;
    *refusal = state == RECORD_UNREADABLE ? unreadable_refusal() : state == RECORD_DAMAGED ? damaged_refusal() : NULL;
    cJSON_Delete(record);
    cJSON_Delete(waiting);
    return sessions;
}

static int write_record(const char *folder, const cJSON *sessions) {
    char *path = path_in(folder, RECORD_FILE);
    char *text = cJSON_PrintUnformatted(sessions);
    int is_written = path != NULL && text != NULL &&
                     spisor_replace_private_file(path, (const uint8_t *)text, strlen(text)) == SPISOR_OK;
    cJSON_free(text);
    spisor_memory_release(path);
    return is_written;
}

/** Puts those that wait and session, which may not wait for want of room, into the record, under its lock. */
static void renew_record(const char *folder, const cJSON *session) {
    cJSON *waiting = waiting_sessions(folder);
    cJSON *record = NULL;
    record_state state = read_record(folder, &record);
    int is_usable = waiting != NULL && (state == RECORD_READ || state == RECORD_DAMAGED);
    cJSON *sessions = is_usable ? with_waiting(record, waiting) : NULL;
    if (sessions != NULL && put_session(sessions, session) && write_record(folder, sessions)) {
        remove_waiting(folder, waiting);
    }
    cJSON_Delete(sessions);
    cJSON_Delete(record);
    cJSON_Delete(waiting);
}

/** Whether name is one spisor_replace_private_file writes a record under before it takes the record's place. */
static int is_unfinished_record(const char *name) {
    size_t begin = strlen(UNFINISHED_BEGIN);
    return strncmp(name, UNFINISHED_BEGIN, begin) == 0 &&
           strspn(name + begin, "0123456789abcdef") == UNFINISHED_NUMBER_LENGTH &&
           strcmp(name + begin + UNFINISHED_NUMBER_LENGTH, UNFINISHED_END) == 0;
}

/** Removes what hooks that were ended while they wrote left in folder; under the lock none is at work on a record. */
static void remove_unfinished(const char *folder, int64_t now) {
    folder_names_state state;
    cJSON *names = folder_names(folder, &state);
    const cJSON *name;
    cJSON_ArrayForEach(name, names) {
        int is_left = is_unfinished_record(name->valuestring) || is_abandoned_waiting(name->valuestring, now);
        char *path = is_left ? path_in(folder, name->valuestring) : NULL;
        if (path != NULL) {
            remove_file(path);
        }
        spisor_memory_release(path);
    }
    cJSON_Delete(names);
}

/** The lock of the record in folder; NULL when it is not to be had at once. */
static spisor_lock *lock_record(const char *folder) {
    spisor_lock *lock = NULL;
    char *path = path_in(folder, LOCK_FILE);
    if (path != NULL) {
        (void)spisor_try_lock_file(path, &lock);
    }
    spisor_memory_release(path);
    return lock;
}

void see_session(const char *folder, const cJSON *told, int64_t seen_at) {
    if (filled_member(told, "session_id") == NULL || spisor_make_directories(folder) != SPISOR_OK) {
        return;
    }
    cJSON *session = told_session(told, seen_at);
    if (session != NULL) {
        leave_session(folder, session, seen_at);
    }
    spisor_lock *lock = session == NULL ? NULL : lock_record(folder);
    if (lock != NULL) {
        renew_record(folder, session);
        remove_unfinished(folder, seen_at);
        spisor_unlock(lock);
    }
    cJSON_Delete(session);
}
