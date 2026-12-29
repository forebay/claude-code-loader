#ifndef ASKING_H
#define ASKING_H

/** @file A page that asks the stand-in for Claude Code (fake_claude), which answers from a scratch folder. */

#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "check.h"
#include "now.h"
#include "program/asker.h"
#include "spisor/allocation.h"
#include "spisor/file.h"
#include "spisor/path.h"
#include "system.h"
#include "text.h"

#if defined(_WIN32)
#include <direct.h>
#define MAKE_FOLDER _mkdir
#else
#include <sys/stat.h>
#define MAKE_FOLDER(path) mkdir(path, 0700)
#endif

#define PATIENCE_MILLISECONDS 60000

typedef struct asking_page {
    char *folder;
    cJSON *environment;
    spisor_program_asked_place place;
} asking_page;

static inline char *below(const char *folder, const char *rest) {
    const char *segments[2] = {folder, rest};
    return spisor_path_join(IS_WINDOWS, segments, 2);
}

/** A folder in parent that was not there, freed: no other test that runs meanwhile gets it too. */
static inline char *new_folder_in(const char *parent, const char *label) {
    char name[128];
    char *folder = NULL;
    int is_made = 0;
    for (int run = 0; !is_made; run++) {
        spisor_memory_release(folder);
        snprintf(name, sizeof name, "%s-%d", label, run);
        folder = below(parent, name);
        is_made = MAKE_FOLDER(folder) == 0;
        if (!is_made && errno != EEXIST) {
            CHECK(!"the folder of the test was made");
            break;
        }
    }
    return folder;
}

static inline char *new_folder(const char *label) {
    return new_folder_in(SCRATCH_PATH, label);
}

static inline void write_text(const char *folder, const char *name, const char *text) {
    char *path = below(folder, name);
    CHECK(spisor_replace_file(path, (const uint8_t *)text, strlen(text)) == SPISOR_OK);
    spisor_memory_release(path);
}

/** The text of the file name in folder, freed; NULL when it is not there. */
static inline char *read_text(const char *folder, const char *name) {
    size_t length = 0;
    spisor_read_outcome outcome;
    char *path = below(folder, name);
    char *text = (char *)spisor_read_file_reporting(path, &length, &outcome);
    spisor_memory_release(path);
    return text;
}

static inline int has_file(const char *folder, const char *name) {
    char *path = below(folder, name);
    int is_there = spisor_probe_file(path) == SPISOR_FILE_PRESENT;
    spisor_memory_release(path);
    return is_there;
}

static inline void remove_text(const char *folder, const char *name) {
    char *path = below(folder, name);
    CHECK(remove(path) == 0);
    spisor_memory_release(path);
}

static inline void open_page(asking_page *page, const char *label) {
    memset(page, 0, sizeof *page);
    page->folder = new_folder(label);
    page->environment = cJSON_CreateObject();
    cJSON_AddStringToObject(page->environment, "TOLD_APPLICATION_FOLDER", page->folder);
    page->place.binary = FAKE_CLAUDE_PATH;
    page->place.environment = page->environment;
    page->place.directory = page->folder;
}

static inline void close_page(asking_page *page) {
    cJSON_Delete(page->environment);
    spisor_memory_release(page->folder);
}

/** Has the stand-in answer as a file recorded from Claude Code says. */
static inline void answer_as_recorded(const asking_page *page, const char *name, const char *recorded) {
    char *text = read_text(RECORDED_FOLDER, recorded);
    CHECK(text != NULL);
    write_text(page->folder, name, text == NULL ? "" : text);
    spisor_memory_release(text);
}

/** What is known once the question is no longer asked, for spisor_program_free_answer. */
static inline spisor_program_answer settled(spisor_program_asker *asker) {
    spisor_program_answer answer;
    memset(&answer, 0, sizeof answer);
    for (int waited = 0; waited < PATIENCE_MILLISECONDS; waited += 10) {
        CHECK(spisor_program_look_at_answer(asker, &answer));
        if (answer.state != SPISOR_PROGRAM_ASKING) {
            return answer;
        }
        spisor_program_free_answer(&answer);
        wait_milliseconds(10);
    }
    CHECK(!"the question was answered in time");
    return answer;
}

/** The answer to question asked once, with more, NULL for none. */
static inline spisor_program_answer answer_to(const asking_page *page, const spisor_program_question *question,
                                              const cJSON *more) {
    spisor_program_asker *asker = spisor_program_open_asker(&page->place, question);
    CHECK(spisor_program_ask(asker, more));
    spisor_program_answer answer = settled(asker);
    spisor_program_close_asker(asker);
    return answer;
}

/** check_text where NULL is a text that is expected not to be there. */
static inline void check_text_or_none(const char *text, const char *expected, const char *label) {
    check_text(text == NULL ? "(none)" : text, expected == NULL ? "(none)" : expected, label);
}

/** Expects answer to hold a value, and tells what stands in its place. */
static inline void expect_answered(const spisor_program_answer *answer, const char *label) {
    if (answer->state != SPISOR_PROGRAM_ANSWERED || answer->value == NULL) {
        const char *message = json_text(answer->refusal, "message");
        fprintf(stderr, "%s: expected an answer, got state %d and \"%s\" after %lld ms\n", label, (int)answer->state,
                message == NULL ? "(nothing)" : message, (long long)(now_milliseconds() - answer->asked_at));
        check_failures++;
    }
}

/** Expects answer to be a failure whose message holds said. */
static inline void expect_failure(const spisor_program_answer *answer, const char *said, const char *label) {
    const char *message = json_text(answer->refusal, "message");
    if (answer->state != SPISOR_PROGRAM_ASKING_FAILED || answer->value != NULL || message == NULL ||
        strstr(message, said) == NULL || json_text(answer->refusal, "fix") == NULL) {
        fprintf(stderr, "%s: expected a failure that says \"%s\", got state %d and \"%s\"\n", label, said,
                (int)answer->state, message == NULL ? "(nothing)" : message);
        check_failures++;
    }
}

/** Expects value to be the JSON expected, compared as it is written. */
static inline void expect_json(const cJSON *value, const char *expected, const char *label) {
    char *text = value == NULL ? NULL : cJSON_PrintUnformatted(value);
    check_text(text, expected, label);
    cJSON_free(text);
}

#endif
