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
#define LARGE "{\"id\":\"large\",\"seenAt\":3}"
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
    memcpy(large, LARGE, sizeof LARGE - 1);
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

/** Writes a list of the sessions `id0` and so on into the record of folder, the first at `newest` and each a millisecond older. */
static void record_sessions(const char *folder, const char *id, int count, int64_t newest) {
    cJSON *record = cJSON_CreateArray();
    for (int index = 0; index < count; index++) {
        char name[16];
        cJSON *session = cJSON_CreateObject();
        snprintf(name, sizeof name, "%s%d", id, index);
        cJSON_AddStringToObject(session, "id", name);
        cJSON_AddNumberToObject(session, "seenAt", (double)(newest - index));
        cJSON_AddItemToArray(record, session);
    }
    char *text = cJSON_PrintUnformatted(record);
    write_text(folder, "sessions.json", text);
    cJSON_free(text);
    cJSON_Delete(record);
}

static void note_session(const char *folder, const char *name, const char *id, int64_t seen_at) {
    char text[64];
    snprintf(text, sizeof text, "{\"id\":\"%s\",\"seenAt\":%lld}", id, (long long)seen_at);
    write_text(folder, name, text);
}

/** Expects 200 sessions in folder, the first two of these ids. */
static void expect_full(const char *folder, const char *first, const char *second, const char *label) {
    cJSON *refusal = NULL;
    cJSON *sessions = sessions_seen(folder, &refusal);
    CHECK(cJSON_GetArraySize(sessions) == 200);
    check_text(json_text(cJSON_GetArrayItem(sessions, 0), "id"), first, label);
    check_text(json_text(cJSON_GetArrayItem(sessions, 1), "id"), second, label);
    cJSON_Delete(refusal);
    cJSON_Delete(sessions);
}

/** The clock ran a year ahead for as long as 200 sessions, and was then put right. */
static void sessions_ahead_of_the_clock_push_no_new_one_out(void) {
    char *folder = new_folder("ahead");
    int64_t now = now_milliseconds();
    record_sessions(folder, "ahead", 200, now + (int64_t)365 * DAY_MILLISECONDS);
    see(folder, "new", now);
    expect_full(folder, "new", "ahead0", "a record ahead of the clock");
    see(folder, "newer", now + 1);
    expect_full(folder, "newer", "new", "the next one");
    spisor_memory_release(folder);
}

static void notes_ahead_of_the_clock_push_no_new_one_out(void) {
    char *folder = new_folder("notes-ahead");
    int64_t now = now_milliseconds();
    for (int index = 0; index < 200; index++) {
        char name[64];
        char id[16];
        snprintf(name, sizeof name, "sessions.waiting.7000000000000000-%016x.json", (unsigned)index);
        snprintf(id, sizeof id, "ahead%d", index);
        note_session(folder, name, id, now + DAY_MILLISECONDS);
    }
    see(folder, "new", now);
    expect_full(folder, "new", "ahead199", "notes ahead of the clock");
    spisor_memory_release(folder);
}

/** A time that is taken back changes where a session stands, and those behind it stand by theirs. */
static void sessions_stand_by_their_time_once_one_was_ahead(void) {
    char *folder = new_folder("ahead-order");
    char record[160];
    int64_t now = now_milliseconds();
    snprintf(record, sizeof record, "[{\"id\":\"ahead\",\"seenAt\":%lld},{\"id\":\"hour\",\"seenAt\":%lld}]",
             (long long)(now + DAY_MILLISECONDS), (long long)(now - 3600000));
    write_text(folder, "sessions.json", record);
    note_session(folder, NOTE("05", "aa"), "days", now - (int64_t)3 * DAY_MILLISECONDS);
    expect_ids(folder, "ahead,hour,days,", "one ahead, before a hook");
    see(folder, "new", now);
    expect_ids(folder, "new,ahead,hour,days,", "one ahead, after a hook");
    spisor_memory_release(folder);
}

/** Of two hooks at once the later one may be the first to record its session, or to note it, with no clock wrong. */
static void a_session_that_started_later_stays_the_last(void) {
    char *folder = new_folder("overtaken");
    int64_t now = now_milliseconds();
    see(folder, "later", now - 10);
    note_session(folder, NOTE("05", "aa"), "noted", now - 20);
    see(folder, "earlier", now - 500);
    expect_ids(folder, "later,noted,earlier,", "two hooks at once");
    spisor_memory_release(folder);
}

static void a_note_without_a_time_is_passed_over(void) {
    char *folder = new_folder("timeless");
    int64_t now = now_milliseconds();
    record_sessions(folder, "ahead", 1, now + DAY_MILLISECONDS);
    write_text(folder, NOTE("05", "aa"), "{\"id\":\"timeless\"}");
    see(folder, "new", now);
    expect_ids(folder, "new,ahead0,", "beside a note without a time");
    CHECK(!has_file(folder, NOTE("05", "aa")));
    spisor_memory_release(folder);
}

/** The path of a folder below parent that is `length` characters long, freed; no name on it is longer than any system takes. */
static char *folder_of_length(const char *parent, size_t length) {
    char *path = spisor_memory_allocate(length + 1);
    size_t begin = strlen(parent);
    CHECK(path != NULL && begin + 1 < length);
    memcpy(path, parent, begin);
    for (size_t index = begin; index < length; index++) {
        path[index] = (index - begin) % 100 == 0 && index + 1 < length ? '/' : 'd';
    }
    path[length] = '\0';
    return path;
}

/** Expects a note in a folder below parent whose path has `length` characters to be read and taken in. */
static void expect_noted_below(const char *parent, size_t length) {
    char *folder = folder_of_length(parent, length);
    CHECK(spisor_make_directories(folder) == SPISOR_OK);
    note_session(folder, NOTE("02", "aa"), "noted", 2);
    expect_ids(folder, "noted,", "a long path");
    see(folder, "new", 4);
    expect_ids(folder, "new,noted,", "taken in at a long path");
    CHECK(!has_file(folder, NOTE("02", "aa")));
    spisor_memory_release(folder);
}

/** Windows takes a path of 260 characters and more only in a form of its own. */
static void notes_are_read_where_the_path_is_long(void) {
    char *parent = new_folder("long");
    expect_noted_below(parent, 230);
    expect_noted_below(parent, 300);
    spisor_memory_release(parent);
}

/** An unfinished note of a time no clock has told is of no hook that is still at work. */
static void an_unfinished_note_of_an_impossible_time_is_removed(void) {
    static const char *const LEFT[] = {"sessions.waiting.8000000000000000-00000000000000aa.json.0000abcd00000001.tmp",
                                       "sessions.waiting.ffffffffffffffff-00000000000000aa.json.0000abcd00000001.tmp"};
    char *folder = new_folder("impossible");
    write_text(folder, LEFT[0], "{");
    write_text(folder, LEFT[1], "{");
    see(folder, "a", now_milliseconds());
    CHECK(!has_file(folder, LEFT[0]) && !has_file(folder, LEFT[1]));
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
    notes_ahead_of_the_clock_push_no_new_one_out();
    sessions_stand_by_their_time_once_one_was_ahead();
    a_session_that_started_later_stays_the_last();
    a_note_without_a_time_is_passed_over();
    notes_are_read_where_the_path_is_long();
    an_unfinished_note_of_an_impossible_time_is_removed();
    return check_summary("sessions_waiting_test");
}
