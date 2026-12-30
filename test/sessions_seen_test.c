#include "asking.h"
#include "folder_names.h"
#include "now.h"
#include "sessions_seen.h"
#include "spisor/lock.h"
#include "thread.h"

#if defined(_WIN32)
#include <direct.h>
#define REMOVE_FOLDER _rmdir
#else
#include <unistd.h>
#define REMOVE_FOLDER rmdir
#endif

/** @file Our record of sessions, written from what Claude Code 2.1.358 told a hook at each way a session starts. */

#define RECORDED                                                                                                       \
    "[{\"id\":\"0b7e1811-ddd6-4e61-b6f8-4601278dac9e\",\"folder\":\"/home/node/orchard\",\"seenAt\":4,"                 \
    "\"model\":\"claude-opus-5-6\",\"title\":\"named\"},"                                                               \
    "{\"id\":\"c796a0d9-fcc2-4b87-b533-d85fdc212012\",\"folder\":\"/home/node/orchard\",\"seenAt\":3,"                 \
    "\"model\":null,\"title\":null},"                                                                                  \
    "{\"id\":\"38d19816-3865-4d2d-bf55-b91d9ef8bbbc\",\"folder\":\"/home/node/orchard\",\"seenAt\":0,"                 \
    "\"model\":\"claude-opus-5-6\",\"title\":null}]"

static void see(const char *folder, const char *told, int64_t seen_at) {
    cJSON *json = cJSON_Parse(told);
    CHECK(json != NULL);
    see_session(folder, json, seen_at);
    cJSON_Delete(json);
}

static void expect_seen(const char *folder, const char *expected, const char *label) {
    cJSON *refusal = NULL;
    cJSON *sessions = sessions_seen(folder, &refusal);
    CHECK(refusal == NULL);
    expect_json(sessions, expected, label);
    cJSON_Delete(sessions);
}

/** How many sessions wait in folder, none of which may hold secret. */
static int count_waiting(const char *folder, const char *secret) {
    folder_names_state state;
    cJSON *names = folder_names(folder, &state);
    const cJSON *name;
    int count = 0;
    cJSON_ArrayForEach(name, names) {
        if (strncmp(name->valuestring, "sessions.waiting.", 17) == 0) {
            char *text = read_text(folder, name->valuestring);
            CHECK(text != NULL && strstr(text, secret) == NULL);
            spisor_memory_release(text);
            count++;
        }
    }
    cJSON_Delete(names);
    return count;
}

static void what_claude_code_tells_is_recorded_without_the_rest(void) {
    char *folder = new_folder("seen");
    char *inside = below(folder, "not-there-yet");
    char *hooks = read_text(RECORDED_FOLDER, "hook.jsonl");
    int64_t seen_at = 0;
    CHECK(hooks != NULL);
    expect_seen(inside, "[]", "no record");
    for (char *line = strtok(hooks, "\r\n"); line != NULL; line = strtok(NULL, "\r\n")) {
        see(inside, line, seen_at++);
    }
    CHECK(seen_at == 5);
    expect_seen(inside, RECORDED, "each way a session starts");
    char *record = read_text(inside, "sessions.json");
    CHECK(record != NULL && strstr(record, "transcript") == NULL && strstr(record, "SessionStart") == NULL);
    spisor_memory_release(record);
    spisor_memory_release(hooks);
    spisor_memory_release(inside);
    spisor_memory_release(folder);
}

static void one_taken_up_again_keeps_its_model_and_never_gets_a_prompt(void) {
    char *folder = new_folder("again");
    see(folder, "{\"session_id\":\"a\",\"cwd\":\"/one\",\"model\":\"opus\",\"session_title\":\"pears\"}", 1);
    see(folder, "{\"session_id\":\"b\",\"cwd\":\"/one\",\"prompt\":\"my secret\"}", 2);
    see(folder, "{\"session_id\":\"a\",\"cwd\":\"/two\",\"source\":\"resume\",\"prompt\":\"my secret\"}", 3);
    expect_seen(folder,
                "[{\"id\":\"a\",\"folder\":\"/two\",\"seenAt\":3,\"model\":\"opus\",\"title\":\"pears\"},"
                "{\"id\":\"b\",\"folder\":\"/one\",\"seenAt\":2,\"model\":null,\"title\":null}]",
                "taken up again");
    char *record = read_text(folder, "sessions.json");
    CHECK(record != NULL && strstr(record, "secret") == NULL);
    see(folder, "{\"cwd\":\"/three\"}", 4);
    char *after = read_text(folder, "sessions.json");
    check_text(after, record, "one without an id");
    spisor_memory_release(after);
    spisor_memory_release(record);
    spisor_memory_release(folder);
}

static void a_damaged_record_is_begun_anew(void) {
    static const char *const DAMAGED[] = {"[{\"id\":\"a\"", "", "{\"id\":\"a\"}", "null"};
    char *folder = new_folder("damaged");
    for (size_t index = 0; index < sizeof DAMAGED / sizeof *DAMAGED; index++) {
        write_text(folder, "sessions.json", DAMAGED[index]);
        cJSON *refusal = NULL;
        CHECK(sessions_seen(folder, &refusal) == NULL);
        check_text(json_text(refusal, "message"), "the record of your earlier sessions is damaged", DAMAGED[index]);
        cJSON_Delete(refusal);
        see(folder, "{\"session_id\":\"b\",\"cwd\":\"/one\"}", 5);
        expect_seen(folder, "[{\"id\":\"b\",\"folder\":\"/one\",\"seenAt\":5,\"model\":null,\"title\":null}]",
                    DAMAGED[index]);
    }
    spisor_memory_release(folder);
}

static void what_is_no_session_in_a_record_is_left_out(void) {
    char *folder = new_folder("odd");
    write_text(folder, "sessions.json", "[1,\"a\",{},{\"id\":7},{\"id\":\"\"}]");
    expect_seen(folder, "[]", "a list with no session in it");
    spisor_memory_release(folder);
}

static void a_record_that_cannot_be_read_is_not_an_empty_one(void) {
    cJSON *refusal = NULL;
    char *folder = new_folder("unreadable");
    char *record = below(folder, "sessions.json");
    CHECK(spisor_make_directories(record) == SPISOR_OK);
    CHECK(sessions_seen(folder, &refusal) == NULL);
    check_text(json_text(refusal, "message"), "the record of your earlier sessions cannot be read", "a folder in its place");
    cJSON_Delete(refusal);
    spisor_memory_release(record);
    spisor_memory_release(folder);
}

static void the_newest_200_are_kept(void) {
    char told[64];
    char *folder = new_folder("many");
    for (int index = 0; index < 203; index++) {
        snprintf(told, sizeof told, "{\"session_id\":\"s%d\",\"cwd\":\"/one\"}", index);
        see(folder, told, index);
    }
    cJSON *sessions = sessions_seen(folder, &(cJSON *){NULL});
    CHECK(cJSON_GetArraySize(sessions) == 200);
    check_text(json_text(cJSON_GetArrayItem(sessions, 0), "id"), "s202", "the newest");
    check_text(json_text(cJSON_GetArrayItem(sessions, 199), "id"), "s3", "the oldest");
    cJSON_Delete(sessions);
    spisor_memory_release(folder);
}

typedef struct hook_run {
    const char *folder;
    const char *name;
} hook_run;

static void see_ten(void *argument) {
    const hook_run *run = argument;
    char told[64];
    for (int index = 0; index < 10; index++) {
        snprintf(told, sizeof told, "{\"session_id\":\"%s%d\",\"cwd\":\"/one\"}", run->name, index);
        see(run->folder, told, index);
    }
}

static void two_hooks_at_once_lose_nothing(void) {
    char *folder = new_folder("two");
    hook_run runs[2] = {{folder, "a"}, {folder, "b"}};
    runtime_thread threads[2];
    for (int index = 0; index < 2; index++) {
        CHECK(runtime_thread_start(&threads[index], see_ten, &runs[index]));
    }
    for (int index = 0; index < 2; index++) {
        runtime_thread_join(&threads[index]);
    }
    cJSON *sessions = sessions_seen(folder, &(cJSON *){NULL});
    CHECK(cJSON_GetArraySize(sessions) == 20);
    cJSON_Delete(sessions);
    spisor_memory_release(folder);
}

/** Claude Code waits for a hook, so one that finds the record held neither waits for it nor loses its session. */
static void what_starts_while_someone_holds_the_record_is_seen_and_taken_in_later(void) {
    char *folder = new_folder("held");
    char *path = below(folder, "sessions.lock");
    spisor_lock *lock = NULL;
    see(folder, "{\"session_id\":\"a\",\"cwd\":\"/one\",\"model\":\"opus\"}", 1);
    CHECK(spisor_lock_file(path, &lock) == SPISOR_OK);
    int64_t before = now_milliseconds();
    for (int index = 0; index < 10; index++) {
        see(folder, "{\"session_id\":\"b\",\"cwd\":\"/one\",\"prompt\":\"my secret\"}", 2 + index);
    }
    see(folder, "{\"session_id\":\"a\",\"cwd\":\"/two\"}", 12);
    CHECK(now_milliseconds() - before < 2000);
#define SEEN_WHILE_HELD                                                                                                \
    "{\"id\":\"a\",\"folder\":\"/two\",\"seenAt\":12,\"model\":\"opus\",\"title\":null},"                                    \
    "{\"id\":\"b\",\"folder\":\"/one\",\"seenAt\":11,\"model\":null,\"title\":null}]"
    expect_seen(folder, "[" SEEN_WHILE_HELD, "while it is held");
    CHECK(count_waiting(folder, "secret") == 11);
    spisor_unlock(lock);
    see(folder, "{\"session_id\":\"c\",\"cwd\":\"/one\"}", 13);
    CHECK(count_waiting(folder, "secret") == 0);
    expect_seen(folder, "[{\"id\":\"c\",\"folder\":\"/one\",\"seenAt\":13,\"model\":null,\"title\":null}," SEEN_WHILE_HELD, "taken in");
    spisor_memory_release(path);
    spisor_memory_release(folder);
}

/** A file no session can be read from is no reason to lose the others, nor to come upon it again at every start. */
static void a_waiting_file_that_is_damaged_is_passed_over_and_removed(void) {
    char *folder = new_folder("waiting-damaged");
    write_text(folder, "sessions.waiting.0000000000000001-00000000000000aa.json", "{\"id\":");
    write_text(folder, "sessions.waiting.0000000000000002-00000000000000ab.json", "{\"id\":\"b\",\"folder\":\"/one\",\"seenAt\":2}");
#define ONLY_B "[{\"id\":\"b\",\"folder\":\"/one\",\"seenAt\":2,\"model\":null,\"title\":null}]"
    expect_seen(folder, ONLY_B, "beside a damaged one");
    see(folder, "{\"session_id\":\"b\"}", 2);
    CHECK(count_waiting(folder, "secret") == 0);
    expect_seen(folder, ONLY_B, "taken in beside a damaged one");
    spisor_memory_release(folder);
}

/** One that waits may have started before those the record already has. */
static void those_taken_in_stand_by_when_they_started(void) {
    char *folder = new_folder("waiting-order");
    write_text(folder, "sessions.json", "[{\"id\":\"c\",\"folder\":\"/new\",\"seenAt\":5},{\"id\":\"a\",\"folder\":\"/one\",\"seenAt\":1}]");
    write_text(folder, "sessions.waiting.0000000000000003-00000000000000aa.json", "{\"id\":\"b\",\"folder\":\"/one\",\"seenAt\":3}");
    write_text(folder, "sessions.waiting.0000000000000004-00000000000000ab.json",
               "{\"id\":\"c\",\"folder\":\"/old\",\"seenAt\":4,\"model\":\"opus\"}");
    expect_seen(folder,
                "[{\"id\":\"c\",\"folder\":\"/new\",\"seenAt\":5,\"model\":\"opus\",\"title\":null},"
                "{\"id\":\"b\",\"folder\":\"/one\",\"seenAt\":3,\"model\":null,\"title\":null},"
                "{\"id\":\"a\",\"folder\":\"/one\",\"seenAt\":1,\"model\":null,\"title\":null}]",
                "by when they started");
    spisor_memory_release(folder);
}

/** A record that cannot be renewed now may be later, so what was to go into it stays. */
static void a_session_outlasts_a_record_that_cannot_be_read(void) {
    char *folder = new_folder("waiting-unreadable");
    char *record = below(folder, "sessions.json");
    CHECK(spisor_make_directories(record) == SPISOR_OK);
    see(folder, "{\"session_id\":\"b\",\"cwd\":\"/one\"}", 2);
    CHECK(REMOVE_FOLDER(record) == 0);
    expect_seen(folder, ONLY_B, "once it can");
    spisor_memory_release(record);
    spisor_memory_release(folder);
}

/** Another hook may still be writing one, which no lock tells. */
static void only_an_old_unfinished_waiting_file_is_taken_away(void) {
    static const char OLD[] = "sessions.waiting.0000000000000001-00000000000000aa.json.0000abcd00000001.tmp";
    static const char NEW[] = "sessions.waiting.0000000000010000-00000000000000aa.json.0000abcd00000001.tmp";
    char *folder = new_folder("waiting-left");
    write_text(folder, OLD, "{");
    write_text(folder, NEW, "{");
    see(folder, "{\"session_id\":\"a\"}", 0x10001);
    CHECK(!has_file(folder, OLD) && has_file(folder, NEW));
    spisor_memory_release(folder);
}

/** @implNote A hook that is ended while it writes leaves the file it wrote to. */
static void what_a_hook_that_was_ended_left_is_taken_away(void) {
    static const char *const LEFT[] = {"sessions.json.0000abcd00000001.tmp", "sessions.json.0000abce00000001.tmp"};
    static const char *const OTHERS[] = {"sessions.json.old", "other.0000abcd00000001.tmp", "sessions.json.pears.tmp"};
    char *folder = new_folder("left");
    for (size_t index = 0; index < 2; index++) {
        write_text(folder, LEFT[index], "[{\"id\":");
    }
    for (size_t index = 0; index < 3; index++) {
        write_text(folder, OTHERS[index], "kept");
    }
    see(folder, "{\"session_id\":\"a\",\"cwd\":\"/one\"}", 1);
    CHECK(!has_file(folder, LEFT[0]) && !has_file(folder, LEFT[1]));
    CHECK(has_file(folder, OTHERS[0]) && has_file(folder, OTHERS[1]) && has_file(folder, OTHERS[2]));
    expect_seen(folder, "[{\"id\":\"a\",\"folder\":\"/one\",\"seenAt\":1,\"model\":null,\"title\":null}]", "the record");
    spisor_memory_release(folder);
}

int main(void) {
    what_claude_code_tells_is_recorded_without_the_rest();
    one_taken_up_again_keeps_its_model_and_never_gets_a_prompt();
    a_damaged_record_is_begun_anew();
    what_is_no_session_in_a_record_is_left_out();
    a_record_that_cannot_be_read_is_not_an_empty_one();
    the_newest_200_are_kept();
    two_hooks_at_once_lose_nothing();
    what_starts_while_someone_holds_the_record_is_seen_and_taken_in_later();
    a_waiting_file_that_is_damaged_is_passed_over_and_removed();
    those_taken_in_stand_by_when_they_started();
    a_session_outlasts_a_record_that_cannot_be_read();
    only_an_old_unfinished_waiting_file_is_taken_away();
    what_a_hook_that_was_ended_left_is_taken_away();
    return check_summary("sessions_seen_test");
}
