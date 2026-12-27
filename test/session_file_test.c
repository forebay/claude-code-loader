#include <stdio.h>
#include <string.h>

#include "check.h"
#include "folder_names.h"
#include "session_file.h"
#include "spisor/allocation.h"
#include "spisor/file.h"
#include "text.h"

#if !defined(_WIN32)
#include <sys/stat.h>
#endif

/** @file The file of one session: whose it is, that it is gone afterwards, and that one left behind goes with the next. */

#define FOLDER SCRATCH_PATH "/session-files"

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
    session_file *file = session_file_write(FOLDER, text, &refusal);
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
    CHECK(count_files() == 4);
    session_file_end(one);
    expect_held(other, "other");
    session_file_end(other);
    session_file_end(NULL);
    CHECK(count_files() == 0);
}

/** A process that was killed leaves its file, that of one that was being written too, and lets go of the lock. */
static void what_nobody_holds_is_removed_by_the_next(void) {
    static const char *const LEFT[] = {FOLDER "/0a.json", FOLDER "/0a.lock", FOLDER "/0b.json", FOLDER "/0c.json.12ab.tmp", FOLDER "/0d.lock"};
    session_file *held = write("held");
    for (size_t index = 0; index < sizeof LEFT / sizeof *LEFT; index++) {
        CHECK(spisor_replace_file(LEFT[index], (const uint8_t *)"left", 4) == SPISOR_OK);
    }
    session_file *next = write("next");
    CHECK(count_files() == 4);
    expect_held(held, "held");
    session_file_end(held);
    session_file_end(next);
    CHECK(count_files() == 0);
}

static void a_folder_that_cannot_be_written_to_is_named(void) {
    cJSON *refusal = NULL;
    CHECK(spisor_replace_file(FOLDER "-taken", (const uint8_t *)"x", 1) == SPISOR_OK);
    CHECK(session_file_write(FOLDER "-taken", "text", &refusal) == NULL);
    const char *message = json_text(refusal, "message");
    CHECK(message != NULL && strstr(message, FOLDER "-taken") != NULL && strstr(message, "nothing was started") != NULL);
    cJSON_Delete(refusal);
}

int main(void) {
    it_is_there_as_long_as_its_session();
    what_nobody_holds_is_removed_by_the_next();
    a_folder_that_cannot_be_written_to_is_named();
    return check_summary("session_file_test");
}
