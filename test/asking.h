#ifndef ASKING_H
#define ASKING_H

/** @file A page that asks the stand-in for Claude Code (fake_claude.c), which answers from a scratch folder. */

#include <stdio.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
#else
#include <time.h>
#endif

#include "ask.h"
#include "check.h"
#include "spisor/allocation.h"
#include "spisor/file.h"
#include "spisor/path.h"
#include "system.h"
#include "text.h"

#define PATIENCE_MILLISECONDS 60000

typedef struct asking_page {
    char *folder;
    cJSON *environment;
    claude_place place;
} asking_page;

static inline char *below(const char *folder, const char *rest) {
    const char *segments[2] = {folder, rest};
    return spisor_path_join(IS_WINDOWS, segments, 2);
}

/** A folder below the scratch path that was not there, freed. */
static inline char *new_folder(const char *label) {
    char name[128];
    char *folder = NULL;
    for (int run = 0; folder == NULL || spisor_probe_file(folder) == SPISOR_FILE_PRESENT; run++) {
        spisor_memory_release(folder);
        snprintf(name, sizeof name, "%s-%d", label, run);
        folder = below(SCRATCH_PATH, name);
    }
    CHECK(spisor_make_directories(folder) == SPISOR_OK);
    return folder;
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

static inline void pause_briefly(void) {
#if defined(_WIN32)
    Sleep(10);
#else
    nanosleep(&(struct timespec){0, 10000000L}, NULL);
#endif
}

static inline void open_page(asking_page *page, const char *label) {
    memset(page, 0, sizeof *page);
    page->folder = new_folder(label);
    page->environment = cJSON_CreateObject();
    cJSON_AddStringToObject(page->environment, "FAKE_CLAUDE_FOLDER", page->folder);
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

/** What is known once the question is no longer asked, for claude_free_answer. */
static inline claude_answer settled(claude_asker *asker) {
    claude_answer answer;
    memset(&answer, 0, sizeof answer);
    for (int waited = 0; waited < PATIENCE_MILLISECONDS; waited += 10) {
        CHECK(claude_look(asker, &answer));
        if (answer.state != CLAUDE_ASKING) {
            return answer;
        }
        claude_free_answer(&answer);
        pause_briefly();
    }
    CHECK(!"the question was answered in time");
    return answer;
}

/** The answer to question asked once, with more, NULL for none. */
static inline claude_answer answer_to(const asking_page *page, const claude_question *question, const cJSON *more) {
    claude_asker *asker = claude_open_asker(&page->place, question);
    CHECK(claude_ask(asker, more));
    claude_answer answer = settled(asker);
    claude_close_asker(asker);
    return answer;
}

/** check_text where NULL is a text that is expected not to be there. */
static inline void check_text_or_none(const char *text, const char *expected, const char *label) {
    check_text(text == NULL ? "(none)" : text, expected == NULL ? "(none)" : expected, label);
}

/** Expects answer to be a failure whose message holds said. */
static inline void expect_failure(const claude_answer *answer, const char *said, const char *label) {
    const char *message = json_text(answer->refusal, "message");
    if (answer->state != CLAUDE_FAILED || answer->value != NULL || message == NULL || strstr(message, said) == NULL ||
        json_text(answer->refusal, "fix") == NULL) {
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
