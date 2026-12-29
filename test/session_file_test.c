#include <stdio.h>
#include <string.h>

#include "check.h"
#include "folder_names.h"
#include "background_jobs.h"
#include "process_alive.h"
#include "session_file.h"
#include "spisor/allocation.h"
#include "spisor/file.h"
#include "text.h"

#if !defined(_WIN32)
#include <sys/stat.h>
#endif

/** @file The file of one session: whose it is, that it is gone afterwards, and that one left behind goes with the next. */

#define FOLDER SCRATCH_PATH "/session-files"
/** An id no system gives. */
#define ENDED_PROCESS 2147483644.0
#define JOBS SCRATCH_PATH "/session-jobs"
#define JOB JOBS "/79204fe6"

static int count_files(void) {
    folder_names_state state;
    cJSON *names = folder_names(FOLDER, &state);
    int count = 0;
    const cJSON *name;
    cJSON_ArrayForEach(name, names) {
        count += name->valuestring[0] != '.';
    }
    cJSON_Delete(names);
    return count;
}

static session_file *write(const char *text) {
    cJSON *refusal = NULL;
    session_file *file = session_file_write(FOLDER, JOBS, text, &refusal);
    CHECK(file != NULL && refusal == NULL);
    return file;
}

static void expect_held(const session_file *file, const char *text) {
    size_t length = 0;
    char *held = (char *)spisor_read_file_reporting(session_file_path(file), &length, &(spisor_read_outcome){SPISOR_READ_FAILED});
    check_text(held == NULL ? "nothing" : held, text, "what is written");
    spisor_memory_release(held);
#if !defined(_WIN32)
    struct stat found;
    CHECK(stat(session_file_path(file), &found) == 0 && (found.st_mode & 0777) == 0600);
#endif
}

static void it_is_there_as_long_as_its_session(void) {
    session_file *one = write("one");
    session_file *other = write("other");
    expect_held(one, "one");
    expect_held(other, "other");
    CHECK(count_files() == 6);
    CHECK(!session_file_end(one));
    expect_held(other, "other");
    session_file_end(other);
    session_file_end(NULL);
    CHECK(count_files() == 0);
}

/** A process that was killed leaves its file, that of one that was being written too, and lets go of the lock. */
static void what_nobody_holds_is_removed_by_the_next(void) {
    static const char *const LEFT[] = {FOLDER "/0a.json", FOLDER "/0a.lock", FOLDER "/0b.json", FOLDER "/0c.json.12ab.tmp", FOLDER "/0d.lock", FOLDER "/0e.jobs"};
    session_file *held = write("held");
    for (size_t index = 0; index < sizeof LEFT / sizeof *LEFT; index++) {
        CHECK(spisor_replace_file(LEFT[index], (const uint8_t *)"left", 4) == SPISOR_OK);
    }
    session_file *next = write("next");
    CHECK(count_files() == 6);
    expect_held(held, "held");
    session_file_end(held);
    session_file_end(next);
    CHECK(count_files() == 0);
}

static void write_text(const char *path, const char *text) {
    CHECK(spisor_replace_file(path, (const uint8_t *)text, strlen(text)) == SPISOR_OK);
}

/** Leaves a file as a process that was killed does, read by the process pid that started at started; how many stay of it then. */
static int count_left_with_reader(double pid, double started) {
    char reader[128];
    snprintf(reader, sizeof reader, "{\"pid\": %.0f, \"started\": %.17g}", pid, started);
    write_text(FOLDER "/0a.json", "left");
    write_text(FOLDER "/0a.reader", reader);
    CHECK(!session_file_end(write("next")));
    return count_files();
}

/** What a killed process started goes on with the file, and one that was given its id later does not, where its start is known. */
static void what_its_reader_still_reads_stays(void) {
    double own = runtime_own_process_id();
    double started = runtime_process_start(own);
    CHECK(started != 0);
    CHECK(count_left_with_reader(own, started) == 2);
    CHECK(count_left_with_reader(own, started + 4096) == 0);
    CHECK(count_left_with_reader(own, 0) == 2);
    CHECK(count_left_with_reader(ENDED_PROCESS, 0) == 0);

    session_file *file = write("read");
    int count = count_files();
    session_file_hold_for(file, own);
    CHECK(count_files() == count + 1);
    CHECK(!session_file_end(file));
    CHECK(count_files() == 0);
}

/** Names file in what a background session is started with again, as Claude Code does. */
static void name_in_job(const session_file *file) {
    cJSON *state = cJSON_CreateObject();
    cJSON *flags = cJSON_AddArrayToObject(state, "respawnFlags");
    cJSON_AddStringToObject(state, "name", "my work");
    CHECK(spisor_make_directories(JOB) == SPISOR_OK);
    cJSON_AddItemToArray(flags, cJSON_CreateString("--settings"));
    cJSON_AddItemToArray(flags, cJSON_CreateString(session_file_path(file)));
    char *text = cJSON_PrintUnformatted(state);
    write_text(JOB "/state.json", text);
    cJSON_free(text);
    cJSON_Delete(state);
}

static void one_a_background_session_names_stays_until_that_is_gone(void) {
    CHECK(spisor_make_directories(JOBS) == SPISOR_OK);
    write_text(JOBS "/pins.json", "[]");
    session_file *named = write("named");
    session_file *other = write("other");
    name_in_job(named);
    CHECK(!session_file_end(other));
    char *path = spisor_memory_duplicate_text(session_file_path(named));
    CHECK(session_file_end(named));
    CHECK(count_files() == 2);
    cJSON *refusal = NULL;
    session_file *elsewhere = session_file_write(FOLDER, SCRATCH_PATH "/no-jobs", "of another home", &refusal);
    CHECK(spisor_probe_file(path) == SPISOR_FILE_PRESENT);
    CHECK(!session_file_end(elsewhere));
    CHECK(remove(JOB "/state.json") == 0);
    session_file *next = write("next");
    CHECK(spisor_probe_file(path) == SPISOR_FILE_MISSING);
    CHECK(!session_file_end(next));
    CHECK(count_files() == 0);
    spisor_memory_release(path);
}

static int is_left(const char *which) {
    cJSON *jobs = background_jobs_called(JOBS, which);
    int is_any_left = 0;
    const cJSON *job;
    CHECK(jobs != NULL);
    cJSON_ArrayForEach(job, jobs) {
        is_any_left = is_any_left || names_left_session_file(FOLDER, job->valuestring);
    }
    cJSON_Delete(jobs);
    return is_any_left;
}

/** Its front door ended with the process that wrote the file. */
static void a_background_session_is_told_whose_window_is_closed(void) {
    session_file *file = write("named");
    name_in_job(file);
    CHECK(!is_left("79204fe6"));
    CHECK(session_file_end(file));
    CHECK(is_left("79204fe6") && is_left("7920") && is_left("--all") && is_left("My Work"));
    CHECK(!is_left("8") && !is_left("work") && !is_left(""));
    write_text(JOB "/state.json", "{\"name\": \"my work\", \"respawnFlags\": [\"--settings\", \"C:/of-the-user.json\"]}");
    CHECK(!is_left("79204fe6"));
    CHECK(remove(JOB "/state.json") == 0);
    CHECK(!is_left("79204fe6") && !is_left("--all"));
    CHECK(!session_file_end(write("next")));
    CHECK(count_files() == 0);
}

static void a_folder_that_cannot_be_written_to_is_named(void) {
    cJSON *refusal = NULL;
    CHECK(spisor_replace_file(FOLDER "-taken", (const uint8_t *)"x", 1) == SPISOR_OK);
    CHECK(session_file_write(FOLDER "-taken", NULL, "text", &refusal) == NULL);
    const char *message = json_text(refusal, "message");
    CHECK(message != NULL && strstr(message, FOLDER "-taken") != NULL && strstr(message, "nothing was started") != NULL);
    cJSON_Delete(refusal);
}

int main(void) {
    it_is_there_as_long_as_its_session();
    what_nobody_holds_is_removed_by_the_next();
    what_its_reader_still_reads_stays();
    one_a_background_session_names_stays_until_that_is_gone();
    a_background_session_is_told_whose_window_is_closed();
    a_folder_that_cannot_be_written_to_is_named();
    return check_summary("session_file_test");
}
