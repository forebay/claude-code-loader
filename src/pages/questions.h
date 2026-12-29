#ifndef PAGES_QUESTIONS_H
#define PAGES_QUESTIONS_H

#include "environment/session.h"
#include "program/asker.h"

/** @file What the pages ask Claude Code. A page names what it shows, and that is asked once it can be. */

typedef enum page_question {
    QUESTION_VERSION,
    QUESTION_LOGIN,
    QUESTION_SESSIONS,
    QUESTION_PLUGINS,
    /** The rules of auto mode. */
    QUESTION_AUTO_MODE,
    /** The change of a plugin, which only page_questions_change asks. */
    QUESTION_PLUGIN_CHANGE,
    /** The check of the servers, which starts them, so it is asked only when page_questions_ask_again says so. */
    QUESTION_SERVER_CHECK,
    PAGE_QUESTION_COUNT
} page_question;

/** One bit for each page_question. */
#define ASKS(question) (1u << (question))

typedef struct page_questions {
    spisor_program_asked_place at;
    /** Claude Code's path, which `at` points at; NULL while there is none. */
    char *binary;
    int is_search_refused;
    spisor_program_asker *askers[PAGE_QUESTION_COUNT];
    int is_due[PAGE_QUESTION_COUNT];
    /** What was known when page_questions_look last looked. */
    spisor_program_answer known[PAGE_QUESTION_COUNT];
    /** What application_state says of it. */
    cJSON *application;
} page_questions;

/** Begins with nothing asked. `changed` is told on another thread, with context, that an answer came. */
void page_questions_start(page_questions *questions, const claude_session *session, void *context, void (*changed)(void *context));

/**
 * Asks the Claude Code at binary, NULL for none and for one whose search was refused, those of `asks` that are due and can
 * be asked by now, and looks at what is known. Another binary than before is asked everything anew, once no change runs. 0
 * when memory runs out.
 */
int page_questions_bring(page_questions *questions, const char *binary, int is_search_refused, unsigned asks);

/** Has those of `asks` asked again by the next page_questions_bring. */
void page_questions_ask_again(page_questions *questions, unsigned asks);

/** Whether there is a Claude Code that can be asked more than its version. */
int page_questions_can_ask(const page_questions *questions);

/** Ends question where it is being asked, for a page that is left; an answer there is stays. */
void page_questions_leave(page_questions *questions, page_question question);

/** Asks for the change of a plugin with words, what plugin_change_words answers; 0 when memory runs out, with none started. */
int page_questions_change(page_questions *questions, const cJSON *words);

/** Whether a change of a plugin runs. */
int is_plugin_changing(const page_questions *questions);

/**
 * Waits as spisor_program_wait_for_asker for the change, 1 where none runs, and looks at what came of it, which is
 * SPISOR_PROGRAM_NOT_ASKED where memory runs out.
 */
int page_questions_wait_for_change(page_questions *questions, unsigned milliseconds);

/** The last answer to question, also while it is asked again and after that failed; NULL for none. */
const cJSON *page_answer(const page_questions *questions, page_question question);

/** Ends what is still asked. */
void page_questions_end(page_questions *questions);

#endif
