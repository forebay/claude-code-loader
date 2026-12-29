#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "asking.h"
#include "folder_names.h"
#include "held_file.h"
#include "now.h"
#include "sessions_seen.h"
#include "thread.h"

#if !defined(_WIN32)
#include <sys/stat.h>
#endif

/**
 * @file
 * The sessions that wait beside the record: what another program or an odd file in the folder does to them, and what a clock
 * that was wrong once does to the record.
 */

#define NOTE(time, number) "sessions.waiting.00000000000000" time "-00000000000000" number ".json"
#define TOO_LARGE ((size_t)2 * 1024 * 1024)
#define DAY_MILLISECONDS 86400000

static void see(const char *folder, const char *id, int64_t seen_at) {
    cJSON *told = cJSON_CreateObject();
    CHECK(cJSON_AddStringToObject(told, "session_id", id) != NULL && cJSON_AddStringToObject(told, "cwd", "/one") != NULL);
    see_session(folder, told, seen_at);
    cJSON_Delete(told);
}

/** Expects the ids of the sessions seen in folder, the last started first, with a comma behind each. */
static void expect_ids(const char *folder, const char *expected, const char *label) {
    char ids[256] = "";
    cJSON *refusal = NULL;
    cJSON *sessions = sessions_seen(folder, &refusal);
    const cJSON *session;
    CHECK(sessions != NULL && refusal == NULL);
    cJSON_ArrayForEach(session, sessions) {
        size_t length = strlen(ids);
        snprintf(ids + length, sizeof ids - length, "%s,", json_text(session, "id"));
    }
    check_text(ids, expected, label);
    cJSON_Delete(refusal);
    cJSON_Delete(sessions);
}

#if defined(_WIN32)

static void see_late(void *folder) {
    see(folder, "late", 3);
}

/** Whether a session called id waits in folder. */
static int is_noted(const char *folder, const char *id) {
    folder_names_state state;
    cJSON *names = folder_names(folder, &state);
    const cJSON *name;
    int is_there = 0;
    cJSON_ArrayForEach(name, names) {
        int is_note = strncmp(name->valuestring, "sessions.waiting.", 17) == 0 && strstr(name->valuestring, ".tmp") == NULL &&
                      strcmp(name->valuestring, NOTE("02", "aa")) != 0;
        char *text = is_note ? read_text(folder, name->valuestring) : NULL;
        is_there |= text != NULL && strstr(text, id) != NULL;
        spisor_memory_release(text);
    }
    cJSON_Delete(names);
    return is_there;
}

/** A hook ends itself two seconds after its start, and another program may hold the files for longer. */
static void a_session_is_noted_before_a_file_that_is_held_is_waited_for(void) {
    char *folder = new_folder("held-files");
    char *record = below(folder, "sessions.json");
    char *note = below(folder, NOTE("02", "aa"));
    held_file held[2];
    runtime_thread hook;
    see(folder, "a", 1);
    write_text(folder, NOTE("02", "aa"), "{\"id\":\"b\",\"seenAt\":2}");
    CHECK(hold_file(&held[0], record) && hold_file(&held[1], note));
    int64_t before = now_milliseconds();
    CHECK(runtime_thread_start(&hook, see_late, folder));
    while (!is_noted(folder, "late") && now_milliseconds() - before < 5000) {
        wait_milliseconds(10);
    }
    CHECK(now_milliseconds() - before < 700);
    runtime_thread_join(&hook);
    let_go(&held[0]);
    let_go(&held[1]);
    expect_ids(folder, "late,b,a,", "once nobody holds them");
    spisor_memory_release(note);
    spisor_memory_release(record);
    spisor_memory_release(folder);
}

#else

/** A hook that opens a pipe nobody writes to waits for ever, so the test's own time limit is what fails. */
static void a_pipe_and_a_broken_link_are_passed_over(void) {
    char *folder = new_folder("odd-notes");
    char *pipe = below(folder, NOTE("02", "aa"));
    char *link = below(folder, NOTE("03", "ab"));
    CHECK(mkfifo(pipe, 0600) == 0 && symlink("nowhere", link) == 0);
    see(folder, "a", 4);
    expect_ids(folder, "a,", "beside a pipe and a broken link");
    CHECK(unlink(pipe) == 0 && unlink(link) == 0);
    spisor_memory_release(link);
    spisor_memory_release(pipe);
    spisor_memory_release(folder);
}

#endif

static void a_folder_is_passed_over_and_what_is_too_large_removed(void) {
    char *folder = new_folder("large-note");
    char *inner = below(folder, NOTE("02", "aa"));
    char *large = spisor_memory_allocate(TOO_LARGE + 1);
    CHECK(spisor_make_directories(inner) == SPISOR_OK && large != NULL);
    memset(large, ' ', TOO_LARGE);
    memcpy(large, "{\"id\":\"large\"}", 14);
    large[TOO_LARGE] = '\0';
    write_text(folder, NOTE("03", "ab"), large);
    expect_ids(folder, "", "what is too large");
    see(folder, "a", 4);
    expect_ids(folder, "a,", "beside a folder");
    CHECK(!has_file(folder, NOTE("03", "ab")) && has_file(folder, NOTE("02", "aa")));
    spisor_memory_release(large);
    spisor_memory_release(inner);
    spisor_memory_release(folder);
}

/** The clock ran a year ahead for as long as 200 sessions, and was then put right. */
static void sessions_ahead_of_the_clock_push_no_new_one_out(void) {
    char *folder = new_folder("ahead");
    int64_t now = now_milliseconds();
    cJSON *record = cJSON_CreateArray();
    for (int index = 0; index < 200; index++) {
        char id[16];
        cJSON *session = cJSON_CreateObject();
        snprintf(id, sizeof id, "ahead%d", index);
        cJSON_AddStringToObject(session, "id", id);
        cJSON_AddNumberToObject(session, "seenAt", (double)(now + (int64_t)365 * DAY_MILLISECONDS - index));
        cJSON_AddItemToArray(record, session);
    }
    char *text = cJSON_PrintUnformatted(record);
    write_text(folder, "sessions.json", text);
    write_text(folder, NOTE("05", "aa"), "{\"id\":\"noted\",\"seenAt\":5}");
    see(folder, "new", now);
    cJSON *refusal = NULL;
    cJSON *sessions = sessions_seen(folder, &refusal);
    CHECK(cJSON_GetArraySize(sessions) == 200);
    check_text(json_text(cJSON_GetArrayItem(sessions, 0), "id"), "new", "the newest");
    check_text(json_text(cJSON_GetArrayItem(sessions, 1), "id"), "noted", "the one that waited");
    check_text(json_text(cJSON_GetArrayItem(sessions, 2), "id"), "ahead0", "the first ahead of the clock");
    CHECK(member(cJSON_GetArrayItem(sessions, 2), "seenAt")->valuedouble <= (double)now_milliseconds());
    cJSON_Delete(sessions);
    cJSON_free(text);
    cJSON_Delete(record);
    spisor_memory_release(folder);
}

int main(void) {
#if defined(_WIN32)
    a_session_is_noted_before_a_file_that_is_held_is_waited_for();
#else
    a_pipe_and_a_broken_link_are_passed_over();
#endif
    a_folder_is_passed_over_and_what_is_too_large_removed();
    sessions_ahead_of_the_clock_push_no_new_one_out();
    return check_summary("sessions_waiting_test");
}
