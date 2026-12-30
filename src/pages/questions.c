#include "pages/questions.h"

#include <string.h>

#include "application.h"
#include "auto_mode.h"
#include "login.h"
#include "plugins.h"
#include "servers.h"
#include "sessions.h"
#include "spisor/allocation.h"
#include "text.h"
#include "version.h"

static const spisor_program_question *const QUESTIONS[PAGE_QUESTION_COUNT] = {&CLAUDE_VERSION_QUESTION, &CLAUDE_LOGIN_QUESTION,
                                                                    &CLAUDE_SESSIONS_QUESTION, &CLAUDE_PLUGINS_QUESTION,
                                                                    &CLAUDE_AUTO_MODE_QUESTION, &CLAUDE_PLUGIN_CHANGE,
                                                                    &CLAUDE_SERVER_CHECK};

static void have_all_due(page_questions *questions) {
    for (int index = 0; index < PAGE_QUESTION_COUNT; index++) {
        questions->is_due[index] = index != QUESTION_PLUGIN_CHANGE && index != QUESTION_SERVER_CHECK;
    }
}

void page_questions_start(page_questions *questions, const claude_session *session, void *context, void (*changed)(void *context)) {
    memset(questions, 0, sizeof *questions);
    questions->at = (spisor_program_asked_place){.environment = session->environment,
                                                 .directory = session->folder,
                                                 .context = context,
                                                 .changed = changed};
    have_all_due(questions);
}

static void forget_known(page_questions *questions) {
    for (int index = 0; index < PAGE_QUESTION_COUNT; index++) {
        spisor_program_free_answer(&questions->known[index]);
    }
    cJSON_Delete(questions->application);
    questions->application = NULL;
}

static void close_askers(page_questions *questions) {
    for (int index = 0; index < PAGE_QUESTION_COUNT; index++) {
        spisor_program_close_asker(questions->askers[index]);
        questions->askers[index] = NULL;
    }
}

static int is_same_text(const char *one, const char *other) {
    return one == NULL || other == NULL ? one == other : strcmp(one, other) == 0;
}

int is_plugin_changing(const page_questions *questions) {
    return questions->known[QUESTION_PLUGIN_CHANGE].state == SPISOR_PROGRAM_ASKING;
}

/** Whether a change runs, also where what is known of it was lost for want of memory. */
static int does_change_run(const page_questions *questions) {
    spisor_program_asker *asker = questions->askers[QUESTION_PLUGIN_CHANGE];
    return is_plugin_changing(questions) || (asker != NULL && !spisor_program_wait_for_asker(asker, 0));
}

static int take_binary(page_questions *questions, const char *binary) {
    if (is_same_text(questions->binary, binary) || does_change_run(questions)) {
        return 1;
    }
    char *copy = binary == NULL ? NULL : spisor_memory_duplicate_text(binary);
    if (binary != NULL && copy == NULL) {
        return 0;
    }
    close_askers(questions);
    forget_known(questions);
    have_all_due(questions);
    spisor_memory_release(questions->binary);
    questions->binary = copy;
    questions->at.binary = copy;
    return 1;
}

static int look_at(page_questions *questions, int index) {
    spisor_program_answer *known = &questions->known[index];
    spisor_program_free_answer(known);
    return questions->askers[index] == NULL || spisor_program_look_at_answer(questions->askers[index], known);
}

static int look(page_questions *questions) {
    int is_whole = 1;
    for (int index = 0; index < PAGE_QUESTION_COUNT; index++) {
        is_whole &= look_at(questions, index);
    }
    cJSON_Delete(questions->application);
    questions->application = application_state(questions->binary, questions->is_search_refused,
                                              questions->known[QUESTION_VERSION].value, questions->at.environment);
    return is_whole && questions->application != NULL;
}

/** @implNote An older Claude Code may read the words of a question as something else, so only its version is asked before. */
int page_questions_can_ask(const page_questions *questions) {
    const char *state = json_text(questions->application, "state");
    return questions->binary != NULL && state != NULL && strcmp(state, "usable") == 0;
}

static int is_askable(const page_questions *questions, int index) {
    return questions->binary != NULL && (index == QUESTION_VERSION || page_questions_can_ask(questions));
}

/** Asks with `more` as spisor_program_ask, *is_begun where it did not run already; 0 when memory runs out. */
static int ask(page_questions *questions, int index, const cJSON *more, int *is_begun) {
    if (questions->askers[index] == NULL) {
        questions->askers[index] = spisor_program_open_asker(&questions->at, QUESTIONS[index]);
    }
    if (questions->askers[index] == NULL) {
        return 0;
    }
    *is_begun = spisor_program_ask(questions->askers[index], more);
    return 1;
}

/** @implNote What is known is set and not looked at, which takes memory: a change that was started runs whatever fails. */
int page_questions_change(page_questions *questions, const cJSON *words) {
    int is_begun = 0;
    if (!ask(questions, QUESTION_PLUGIN_CHANGE, words, &is_begun)) {
        return 0;
    }
    spisor_program_free_answer(&questions->known[QUESTION_PLUGIN_CHANGE]);
    questions->known[QUESTION_PLUGIN_CHANGE].state = SPISOR_PROGRAM_ASKING;
    return 1;
}

int page_questions_wait_for_change(page_questions *questions, unsigned milliseconds) {
    spisor_program_asker *asker = questions->askers[QUESTION_PLUGIN_CHANGE];
    if (asker != NULL && !spisor_program_wait_for_asker(asker, milliseconds)) {
        return 0;
    }
    (void)look_at(questions, QUESTION_PLUGIN_CHANGE);
    return 1;
}

/**
 * Asks what is due of `asks`; 0 when memory runs out. *is_any_asked is set where something was.
 *
 * @implNote What still runs stays due: it was begun before it was wanted anew, and may answer with what was true then.
 */
static int ask_due(page_questions *questions, unsigned asks, int *is_any_asked) {
    for (int index = 0; index < PAGE_QUESTION_COUNT; index++) {
        if (!questions->is_due[index] || (asks & ASKS(index)) == 0 || !is_askable(questions, index)) {
            continue;
        }
        int is_begun = 0;
        if (!ask(questions, index, NULL, &is_begun)) {
            return 0;
        }
        questions->is_due[index] = !is_begun;
        *is_any_asked |= is_begun;
    }
    return 1;
}

int page_questions_bring(page_questions *questions, const char *binary, int is_search_refused, unsigned asks) {
    int is_any_asked = 0;
    questions->is_search_refused = is_search_refused;
    return take_binary(questions, binary) && look(questions) && ask_due(questions, asks, &is_any_asked) &&
           (!is_any_asked || look(questions));
}

void page_questions_ask_again(page_questions *questions, unsigned asks) {
    for (int index = 0; index < PAGE_QUESTION_COUNT; index++) {
        questions->is_due[index] |= (asks & ASKS(index)) != 0;
    }
}

void page_questions_leave(page_questions *questions, page_question question) {
    questions->is_due[question] = 0;
    if (questions->askers[question] != NULL) {
        spisor_program_leave_asker(questions->askers[question]);
        (void)look_at(questions, question);
    }
}

const cJSON *page_answer(const page_questions *questions, page_question question) {
    const spisor_program_answer *known = &questions->known[question];
    return known->value != NULL ? known->value : known->earlier;
}

void page_questions_end(page_questions *questions) {
    close_askers(questions);
    forget_known(questions);
    spisor_memory_release(questions->binary);
    questions->binary = NULL;
}
