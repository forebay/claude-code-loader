#include "sessions_waiting.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "folder_names.h"
#include "path_in.h"
#include "plain_file.h"
#include "said.h"
#include "spisor/allocation.h"
#include "spisor/file.h"
#include "spisor/json_file.h"
#include "text.h"

#define BEGIN "sessions.waiting."
#define END ".json"
#define UNFINISHED_END ".tmp"
#define NUMBER_LENGTH 16
#define NAME_LENGTH (sizeof BEGIN - 1 + NUMBER_LENGTH + 1 + NUMBER_LENGTH + sizeof END - 1)
#define ABANDONED_MILLISECONDS 60000
#define MOST_BYTES ((size_t)1024 * 1024)

/** FNV-1a of text. */
static uint64_t number_of(const char *text) {
    uint64_t number = 14695981039346656037u;
    for (; *text != '\0'; text++) {
        number = (number ^ (unsigned char)*text) * 1099511628211u;
    }
    return number;
}

static int begins_with_number(const char *text) {
    return strspn(text, "0123456789abcdef") == NUMBER_LENGTH;
}

/** Whether name begins with one of a waiting session, whatever follows. */
static int begins_as_waiting(const char *name) {
    const char *number = name + sizeof BEGIN - 1;
    return strncmp(name, BEGIN, sizeof BEGIN - 1) == 0 && begins_with_number(number) && number[NUMBER_LENGTH] == '-' &&
           begins_with_number(number + NUMBER_LENGTH + 1) &&
           strncmp(number + 2 * NUMBER_LENGTH + 1, END, sizeof END - 1) == 0;
}

/** Whether the time name was begun at is more than a minute from now, before or after it. */
static int is_begun_long_from(const char *name, int64_t now) {
    uint64_t begun = strtoull(name + sizeof BEGIN - 1, NULL, 16);
    uint64_t then = (uint64_t)now;
    return (begun > then ? begun - then : then - begun) > ABANDONED_MILLISECONDS;
}

int is_abandoned_waiting(const char *name, int64_t now) {
    size_t length = strlen(name);
    return begins_as_waiting(name) && length > NAME_LENGTH &&
           strcmp(name + length - (sizeof UNFINISHED_END - 1), UNFINISHED_END) == 0 &&
           is_begun_long_from(name, now);
}

/** @implNote The time and the session name the file, so two hooks write one only when they were told the same. */
void leave_session(const char *folder, const cJSON *session, int64_t seen_at) {
    char name[NAME_LENGTH + 1];
    char *text = cJSON_PrintUnformatted(session);
    snprintf(name, sizeof name, BEGIN "%016llx-%016llx" END, (unsigned long long)seen_at,
             (unsigned long long)number_of(json_text(session, "id")));
    char *path = path_in(folder, name);
    if (text != NULL && path != NULL) {
        (void)spisor_replace_private_file(path, (const uint8_t *)text, strlen(text));
    }
    spisor_memory_release(path);
    cJSON_free(text);
}

/** The session text holds, or null when it is damaged or says no time; NULL when memory runs out. */
static cJSON *session_in(const uint8_t *text, size_t length) {
    spisor_json_file_state state = SPISOR_JSON_FILE_ABSENT;
    cJSON *session = text == NULL ? NULL : spisor_parse_json_text(text, length, &state);
    int is_session = filled_text(json_text(session, "id")) != NULL && cJSON_IsNumber(member(session, "seenAt"));
    if (state == SPISOR_JSON_FILE_OUT_OF_MEMORY || is_session) {
        return session;
    }
    cJSON_Delete(session);
    return cJSON_CreateNull();
}

/** Adds the session in the file called name to waiting; 0 when memory runs out. */
static int add_waiting(cJSON *waiting, const char *folder, const char *name) {
    size_t length = 0;
    plain_file_state state = PLAIN_FILE_OUT_OF_MEMORY;
    char *path = path_in(folder, name);
    uint8_t *text = path == NULL ? NULL : read_plain_file(path, MOST_BYTES, &length, &state);
    int is_told = state == PLAIN_FILE_READ || state == PLAIN_FILE_TOO_LARGE;
    int is_added = is_told ? add_new_item(waiting, name, session_in(text, length)) : state == PLAIN_FILE_PASSED_OVER;
    spisor_memory_release(text);
    spisor_memory_release(path);
    return is_added;
}

cJSON *waiting_sessions(const char *folder) {
    folder_names_state state;
    cJSON *names = folder_names(folder, &state);
    cJSON *waiting = state == FOLDER_NAMES_OUT_OF_MEMORY ? NULL : cJSON_CreateObject();
    int is_whole = waiting != NULL;
    const cJSON *name;
    cJSON_ArrayForEach(name, names) {
        if (is_whole && begins_as_waiting(name->valuestring) && strlen(name->valuestring) == NAME_LENGTH) {
            is_whole = add_waiting(waiting, folder, name->valuestring);
        }
    }
    cJSON_Delete(names);
    return whole_or_nothing(waiting, is_whole);
}

void remove_waiting(const char *folder, const cJSON *waiting) {
    const cJSON *session;
    cJSON_ArrayForEach(session, waiting) {
        char *path = path_in(folder, session->string);
        if (path != NULL) {
            remove_file(path);
        }
        spisor_memory_release(path);
    }
}
