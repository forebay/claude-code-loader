#include "sessions_seen.h"

#include <string.h>

#include "cli/refusal.h"
#include "folder_names.h"
#include "now.h"
#include "path_in.h"
#include "said.h"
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
#define LOCK_MILLISECONDS 200
#define LOCK_PAUSE_MILLISECONDS 10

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

/** Adds the sessions of record to sessions, without the one called id, up to the most kept; 0 when memory runs out. */
static int add_recorded(cJSON *sessions, const cJSON *record, const char *id) {
    int count = cJSON_GetArraySize(sessions);
    const cJSON *kept;
    cJSON_ArrayForEach(kept, items_of(record)) {
        const char *other = filled_member(kept, "id");
        if (count < MOST_SESSIONS && other != NULL && (id == NULL || strcmp(other, id) != 0)) {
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

cJSON *sessions_seen(const char *folder, cJSON **refusal) {
    cJSON *record = NULL;
    record_state state = read_record(folder, &record);
    cJSON *sessions = state == RECORD_READ ? cJSON_CreateArray() : NULL;
    *refusal = state == RECORD_UNREADABLE ? unreadable_refusal() : state == RECORD_DAMAGED ? damaged_refusal() : NULL;
    sessions = whole_or_nothing(sessions, sessions != NULL && add_recorded(sessions, record, NULL));
    cJSON_Delete(record);
    return sessions;
}

static const cJSON *recorded_as(const cJSON *record, const char *id) {
    const cJSON *kept;
    cJSON_ArrayForEach(kept, items_of(record)) {
        const char *other = json_text(kept, "id");
        if (other != NULL && strcmp(other, id) == 0) {
            return kept;
        }
    }
    return NULL;
}

/** Adds what told says under told_name, and what the record already says under name when it does not. */
static int add_newest(cJSON *session, const char *name, const cJSON *told, const char *told_name, const cJSON *kept) {
    return filled_member(told, told_name) != NULL ? add_text_or_null(session, name, told, told_name)
                                                : add_text_or_null(session, name, kept, name);
}

/** @implNote Claude Code tells the model of a new session only, so one taken up again keeps the model it had. */
static cJSON *told_session(const cJSON *told, const cJSON *kept, int64_t seen_at) {
    cJSON *session = cJSON_CreateObject();
    return whole_or_nothing(session, session != NULL && add_text_or_null(session, "id", told, "session_id") &&
                                         add_newest(session, "folder", told, "cwd", kept) &&
                                         cJSON_AddNumberToObject(session, "seenAt", (double)seen_at) != NULL &&
                                         add_newest(session, "model", told, "model", kept) &&
                                         add_newest(session, "title", told, "session_title", kept));
}

static void write_record(const char *folder, const cJSON *sessions) {
    char *path = path_in(folder, RECORD_FILE);
    char *text = cJSON_PrintUnformatted(sessions);
    if (path != NULL && text != NULL) {
        (void)spisor_replace_private_file(path, (const uint8_t *)text, strlen(text));
    }
    cJSON_free(text);
    spisor_memory_release(path);
}

static void renew_record(const char *folder, const cJSON *told, int64_t seen_at) {
    const char *id = json_text(told, "session_id");
    cJSON *record = NULL;
    record_state state = read_record(folder, &record);
    cJSON *sessions = state == RECORD_READ || state == RECORD_DAMAGED ? cJSON_CreateArray() : NULL;
    if (sessions != NULL && add_list_item(sessions, told_session(told, recorded_as(record, id), seen_at)) &&
        add_recorded(sessions, record, id)) {
        write_record(folder, sessions);
    }
    cJSON_Delete(sessions);
    cJSON_Delete(record);
}

/** Whether name is one spisor_replace_private_file writes a record under before it takes the record's place. */
static int is_unfinished_record(const char *name) {
    size_t begin = strlen(UNFINISHED_BEGIN);
    return strncmp(name, UNFINISHED_BEGIN, begin) == 0 &&
           strspn(name + begin, "0123456789abcdef") == UNFINISHED_NUMBER_LENGTH &&
           strcmp(name + begin + UNFINISHED_NUMBER_LENGTH, UNFINISHED_END) == 0;
}

/** Removes what hooks that were ended while they wrote left in folder; under the lock none is at work on one. */
static void remove_unfinished_records(const char *folder) {
    folder_names_state state;
    cJSON *names = folder_names(folder, &state);
    const cJSON *name;
    cJSON_ArrayForEach(name, names) {
        char *path = is_unfinished_record(name->valuestring) ? path_in(folder, name->valuestring) : NULL;
        if (path != NULL) {
            remove_file(path);
        }
        spisor_memory_release(path);
    }
    cJSON_Delete(names);
}

/** The lock of the record in folder, waited for no longer than LOCK_MILLISECONDS; NULL when it is not to be had. */
static spisor_lock *lock_record(const char *folder) {
    spisor_lock *lock = NULL;
    char *path = path_in(folder, LOCK_FILE);
    int64_t due = now_milliseconds() + LOCK_MILLISECONDS;
    for (int waited = 0; path != NULL && waited <= LOCK_MILLISECONDS; waited += LOCK_PAUSE_MILLISECONDS) {
        if (spisor_try_lock_file(path, &lock) != SPISOR_NONE || now_milliseconds() >= due) {
            break;
        }
        wait_milliseconds(LOCK_PAUSE_MILLISECONDS);
    }
    spisor_memory_release(path);
    return lock;
}

void see_session(const char *folder, const cJSON *told, int64_t seen_at) {
    if (filled_member(told, "session_id") == NULL || spisor_make_directories(folder) != SPISOR_OK) {
        return;
    }
    spisor_lock *lock = lock_record(folder);
    if (lock != NULL) {
        renew_record(folder, told, seen_at);
        remove_unfinished_records(folder);
        spisor_unlock(lock);
    }
}
