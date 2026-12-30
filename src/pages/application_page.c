#include "pages/own.h"

#include <string.h>

#include "application.h"
#include "claude.h"
#include "pages/claude_state.h"
#include "pages/paint.h"
#include "pages/programs.h"
#include "pages/question.h"
#include "spisor/allocation.h"
#include "spisor/definition.h"
#include "text.h"

#define AGAIN_KEY "r"
#define MOST_NOTES 3

/** What is said of a command of the vendor's before it is run. */
typedef struct command_words {
    const char *title;
    const char *yes;
    /** What it does on this computer. */
    const char *does;
} command_words;

static const command_words INSTALLING = {"Install " CLAUDE_LABEL "?", "run it in this terminal",
                                         "It fetches a program from claude.ai and runs it."};
static const command_words UPDATING = {"Update " CLAUDE_LABEL "?", "run it in this terminal",
                                       CLAUDE_LABEL " then fetches its newest version and puts it in place of this one."};

int is_application_offered(const claude_pages *pages) {
    return cJSON_IsObject(member(pages->questions.application, "command"));
}

static int is_missing(const claude_pages *pages) {
    return pages->facts.binary == NULL;
}

/** Where a Claude Code that was not found was looked for. */
static const char *looked_for(const claude_pages *pages, page_texts *texts) {
    const char *places = page_text_taken(texts, claude_places_said(pages->place->session->environment));
    return page_text_joined(texts, "It was not found ", places, ".", NULL);
}

static const char *question_of(const claude_pages *pages, page_texts *texts) {
    const cJSON *application = pages->questions.application;
    const char *ended = pages->has_run_command ? "The command ended, and " : "";
    const char *still = pages->has_run_command ? "still " : "";
    if (is_missing(pages)) {
        return page_text_joined(texts, ended, CLAUDE_LABEL " is ", still, "not on this computer. Its vendor installs it with:", NULL);
    }
    return page_text_joined(texts, ended, CLAUDE_LABEL " is ", still, json_text(application, "version"), ". cc needs ",
                            json_text(application, "lowest"), " or later. Its vendor updates it with:", NULL);
}

/** Tells that there is nothing to install or to update, or not known what. */
static void tell_no_command(claude_pages *pages, page_texts *texts) {
    const cJSON *refusal = pages->facts.search_refusal;
    const char *said = refusal != NULL ? page_text_of_refusal(texts, refusal) : "There is nothing to install or to update.";
    if (pages->is_looking_for_application) {
        pages->writer->back(pages->writer->context);
        return;
    }
    paint_gone(pages->writer, claude_version_said(pages, texts), said);
    pages->writer->key(pages->writer->context, AGAIN_KEY, "look again");
}

static void tell(claude_pages *pages, page_texts *texts) {
    const command_words *words = is_missing(pages) ? &INSTALLING : &UPDATING;
    const char *command = json_text(member(pages->questions.application, "command"), "text");
    runtime_pages_note notes[MOST_NOTES] = {SPISOR_INIT(runtime_pages_note), SPISOR_INIT(runtime_pages_note),
                                            SPISOR_INIT(runtime_pages_note)};
    runtime_pages_question question = SPISOR_INIT(runtime_pages_question);
    if (command == NULL) {
        tell_no_command(pages, texts);
        pages->is_looking_for_application = 0;
        return;
    }
    pages->is_looking_for_application = 0;
    notes[0].text = command;
    notes[0].role = TERMINAL_ROLE_ACCENT_TEXT;
    notes[1].text = words->does;
    notes[1].role = TERMINAL_ROLE_TEXT_MUTED;
    notes[2].text = is_missing(pages) ? looked_for(pages, texts) : NULL;
    notes[2].role = TERMINAL_ROLE_TEXT_MUTED;
    question.title = words->title;
    question.question = question_of(pages, texts);
    question.notes = notes;
    question.note_count = is_missing(pages) ? 3 : 2;
    page_ask(pages, texts, &question, words->yes);
    pages->writer->key(pages->writer->context, AGAIN_KEY, "look again");
}

static void look_again(claude_pages *pages) {
    pages->is_looking_for_application = 1;
    pages_read_again(pages);
    page_questions_ask_again(&pages->questions, ASKS(QUESTION_VERSION) | ASKS(QUESTION_LOGIN));
}

/**
 * Registers the loader in the Claude Code the vendor's command brought, if it did.
 *
 * @implNote The command's exit code tells nothing of that (application.h), and a start would register it too, but until then
 * a `claude` started without cc would not know it.
 */
static void register_loader(claude_pages *pages, page_texts *texts) {
    const claude_pages_place *place = pages->place;
    char *binary = NULL;
    cJSON *refusal = NULL;
    int is_there = place->find(place->context, &binary, &refusal) && binary != NULL;
    cJSON_Delete(refusal);
    refusal = NULL;
    if (is_there && !place->registers(place->context, &refusal)) {
        pages_set_news(pages, HOME_PAGE,
                       page_text_joined(texts, CLAUDE_LABEL " is there, but cc is not entered in it yet: ",
                                        page_text_of_refusal(texts, refusal), " The next start tries it again.", NULL),
                       TERMINAL_ROLE_DANGER_TEXT);
    }
    cJSON_Delete(refusal);
    spisor_memory_release(binary);
}

/** @implNote What the vendor's command says last may be what the user has to do about their PATH, so it stands for a key. */
static void run_command(claude_pages *pages, page_texts *texts) {
    const cJSON *command = member(pages->questions.application, "command");
    const cJSON *environment = pages->place->session->environment;
    cJSON *refusal = NULL;
    int exit_code = 0;
    if (!pages_hand_over(pages, APPLICATION_PAGE)) {
        return;
    }
    pages->has_run_command = run_application_command(command, json_text(command, "text"), environment, &exit_code, &refusal);
    if (pages->has_run_command) {
        register_loader(pages, texts);
        pages_await_key(pages);
    } else {
        pages_set_refusal(pages, texts, APPLICATION_PAGE, refusal);
    }
    cJSON_Delete(refusal);
    pages_stand(pages, "no");
    look_again(pages);
}

static int chosen(claude_pages *pages, page_texts *texts, const char *row, const char *key) {
    uint32_t reply = page_reply(pages, row, key);
    if (strcmp(key, AGAIN_KEY) == 0) {
        look_again(pages);
    } else if (reply == RUNTIME_PAGES_ANSWER_NO) {
        pages->writer->back(pages->writer->context);
    } else if (reply == RUNTIME_PAGES_ANSWER_YES && is_application_offered(pages)) {
        run_command(pages, texts);
    }
    return 1;
}

const own_page OWN_APPLICATION_PAGE = {APPLICATION_PAGE, ASKS(QUESTION_VERSION), tell, chosen, NULL, NULL};
