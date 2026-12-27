#include "pages/plugin_work.h"

#include <stdio.h>
#include <string.h>

#include "claude.h"
#include "cli/output.h"
#include "spisor/allocation.h"
#include "text.h"

/** What is said of a change, each behind or before the name of what it is for. */
typedef struct change_words {
    const char *runs;
    const char *is_done;
    const char *was_done;
    const char *is_not_done;
    const char *purpose;
} change_words;

static const change_words WORDS[] = {
    {"switching on", "is on", "was on already", "Not switched on.", "To switch on "},
    {"switching off", "is off", "was off already", "Not switched off.", "To switch off "},
    {"updating", "is updated", "is the newest already", "Not updated.", "To update "},
    {"adding", "is installed", "was installed already", "Not installed.", "To install "},
    {"removing", "is removed", "was not there any more", "Not removed.", "To remove "},
    {"adding", "is added", "was there already", "Not added.", "To add "},
};

static const change_words *words_of(const claude_pages *pages) {
    return &WORDS[pages->work.change];
}

static int copy_text(char **copy, const char *text) {
    *copy = text == NULL ? NULL : spisor_memory_duplicate_text(text);
    return text == NULL || *copy != NULL;
}

void plugin_work_forget(claude_pages *pages) {
    spisor_memory_release(pages->work.id);
    spisor_memory_release(pages->work.scope);
    spisor_memory_release(pages->work.name);
    cJSON_Delete(pages->work.command);
    pages->work = (plugin_work){PLUGIN_SWITCH_ON, NULL, NULL, NULL, NULL, 0};
}

int plugin_work_plan(claude_pages *pages, plugin_change change, const char *id, const char *scope, const char *name) {
    if (pages->work.is_running) {
        return 1;
    }
    plugin_work_forget(pages);
    pages->work.change = change;
    int is_whole = copy_text(&pages->work.id, id);
    is_whole &= copy_text(&pages->work.scope, scope);
    is_whole &= copy_text(&pages->work.name, name);
    if (!is_whole) {
        plugin_work_forget(pages);
    }
    return is_whole;
}

int plugin_work_start(claude_pages *pages, const char *agreement) {
    plugin_work *work = &pages->work;
    if (work->is_running || work->id == NULL || pages->questions.binary == NULL) {
        return 1;
    }
    cJSON *words = plugin_change_words(work->change, work->id, work->scope, agreement);
    work->is_running = words != NULL && page_questions_change(&pages->questions, words);
    cJSON_Delete(words);
    return work->is_running;
}

static int is_same(const char *one, const char *other) {
    return one == NULL || other == NULL ? one == other : strcmp(one, other) == 0;
}

const char *plugin_work_said(const claude_pages *pages, page_texts *texts, const char *id, const char *scope) {
    const plugin_work *work = &pages->work;
    int is_marketplace = work->change == PLUGIN_ADD_MARKETPLACE;
    int is_it = id == NULL ? is_marketplace : !is_marketplace && is_same(work->id, id) && is_same(work->scope, scope);
    return work->is_running && is_it ? page_text_joined(texts, words_of(pages)->runs, "...", NULL) : NULL;
}

const char *plugin_work_purpose(const claude_pages *pages, page_texts *texts) {
    return page_text_joined(texts, words_of(pages)->purpose, pages->work.name, NULL);
}

static const char *done_said(const claude_pages *pages, page_texts *texts, const cJSON *changed) {
    int is_new = cJSON_IsTrue(member(changed, "needsRestart"));
    int is_kept = is_new && pages->work.change != PLUGIN_ADD_MARKETPLACE;
    const char *came = is_new ? words_of(pages)->is_done : words_of(pages)->was_done;
    return page_text_joined(texts, pages->work.name, " ", came, ".",
                            is_kept ? " Sessions that are open go on as before until they are started anew." : "", NULL);
}

/** Why it is not done, whose command is then asked about on a page of its own or cannot be agreed to. */
static const char *undone_said(const claude_pages *pages, page_texts *texts, const cJSON *changed) {
    const cJSON *command = member(changed, "command");
    const char *message = json_text(changed, "message");
    const char *undone = words_of(pages)->is_not_done;
    if (json_text(command, "agreement") != NULL) {
        return page_text_joined(texts, undone, " Its marketplace wants to run a command first, which the page of the plugins asks about.",
                                NULL);
    }
    if (cJSON_IsObject(command)) {
        return page_text_joined(texts, undone, " Its marketplace wants to run `", json_text(command, "text"),
                                "`, which cannot be agreed to from here: use /plugin in " CLAUDE_LABEL ".", NULL);
    }
    return message == NULL ? page_text_joined(texts, undone, " " CLAUDE_LABEL " does not say why.", NULL)
                           : page_text_joined(texts, undone, " " CLAUDE_LABEL " says: ", message, NULL);
}

/** What came of the change that is known by now, in the terminal_role *role. */
static const char *end_said(const claude_pages *pages, page_texts *texts, uint32_t *role) {
    const claude_answer *known = &pages->questions.known[QUESTION_PLUGIN_CHANGE];
    int is_done = cJSON_IsTrue(member(known->value, "isDone"));
    *role = is_done ? TERMINAL_ROLE_TEXT : TERMINAL_ROLE_DANGER_TEXT;
    return known->state == CLAUDE_FAILED ? page_text_of_refusal(texts, known->refusal)
           : is_done                     ? done_said(pages, texts, known->value)
                                         : undone_said(pages, texts, known->value);
}

/** Keeps the command of the marketplace, which the user is asked about; 0 when memory runs out. */
static int keep_command(claude_pages *pages) {
    const cJSON *command = member(pages->questions.known[QUESTION_PLUGIN_CHANGE].value, "command");
    if (json_text(command, "agreement") == NULL) {
        return 1;
    }
    cJSON_Delete(pages->work.command);
    pages->work.command = cJSON_Duplicate(command, 1);
    return pages->work.command != NULL;
}

int plugin_work_settle(claude_pages *pages, page_texts *texts, const char *page) {
    uint32_t role = TERMINAL_ROLE_TEXT;
    if (!pages->work.is_running || is_plugin_changing(&pages->questions)) {
        return 0;
    }
    const char *said = end_said(pages, texts, &role);
    if (!keep_command(pages) || texts->has_failed) {
        texts->has_failed = 1;
        return 0;
    }
    pages->work.is_running = 0;
    pages_set_news(pages, page, said, role);
    page_questions_ask_again(&pages->questions, ASKS(QUESTION_PLUGINS));
    return 1;
}

static void say_line(const char *text) {
    char *printable = cli_printable(text);
    fprintf(stderr, "cc: %s\n", printable == NULL ? "a plugin was changed" : printable);
    spisor_memory_release(printable);
}

void plugin_work_finish(claude_pages *pages, unsigned patience_milliseconds) {
    page_texts texts = {NULL, 0};
    uint32_t role;
    if (!pages->work.is_running) {
        return;
    }
    if (!page_questions_wait_for_change(&pages->questions, 0)) {
        say_line(page_text_joined(&texts, "waits for " CLAUDE_LABEL ", which is ", words_of(pages)->runs, " ", pages->work.name, NULL));
    }
    if (!page_questions_wait_for_change(&pages->questions, patience_milliseconds)) {
        say_line("it was not done in time and is ended now: look at the plugins again to see how it is");
    } else {
        say_line(end_said(pages, &texts, &role));
    }
    page_texts_end(&texts);
}
