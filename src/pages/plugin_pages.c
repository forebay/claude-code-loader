#include "pages/own.h"

#include <string.h>

#include "claude.h"
#include "pages/paint.h"
#include "pages/plugin_rows.h"
#include "pages/plugin_work.h"
#include "pages/question.h"
#include "shown_address.h"
#include "spisor/allocation.h"
#include "spisor/definition.h"
#include "text.h"

/** @file The pages behind that of the plugins: one plugin, and what is asked before it is changed. */

/* One plugin. */

static const char *place_said(const cJSON *plugin) {
    static const char *const SAID[][2] = {{"user", "Installed for you, in every folder."},
                                          {"project", "Installed for this project, for everyone who works on it."},
                                          {"local", "Installed for this project, for you alone."},
                                          {"managed", "Installed by your organization."}};
    const char *scope = json_text(plugin, "scope");
    for (size_t index = 0; scope != NULL && index < sizeof SAID / sizeof *SAID; index++) {
        if (strcmp(SAID[index][0], scope) == 0) {
            return SAID[index][1];
        }
    }
    return "Where it is installed is not told.";
}

static void say(const claude_pages *pages, const char *text, uint32_t role) {
    if (text[0] != '\0') {
        pages->writer->text(pages->writer->context, text, role);
    }
}

static void tell_plugin(claude_pages *pages, page_texts *texts) {
    const cJSON *plugin = plugin_of_row(pages, pages->shown_plugin);
    const cJSON *error;
    if (plugin == NULL) {
        paint_gone(pages->writer, "Plugin", "It is not there any more.");
        return;
    }
    const char *version = page_text_visible(texts, json_text(plugin, "version"));
    const char *marketplace = json_text(plugin, "marketplace");
    int is_built_in = cJSON_IsTrue(member(plugin, "isBuiltIn"));
    terminal_cell standing = plugin_standing(pages, texts, plugin);
    pages->writer->title(pages->writer->context, json_text(plugin, "name"), version);
    say(pages, page_text_joined(texts, page_text_begun_large(texts, standing.text), ".", NULL), standing.role);
    cJSON_ArrayForEach(error, member(plugin, "errors")) {
        say(pages, page_text_visible(texts, error->valuestring), TERMINAL_ROLE_WARNING_TEXT);
    }
    say(pages, page_text_visible(texts, json_text(plugin, "summary")), TERMINAL_ROLE_TEXT);
    if (marketplace != NULL && !is_built_in) {
        say(pages, page_text_joined(texts, "From the marketplace ", marketplace, ".", NULL), TERMINAL_ROLE_TEXT_MUTED);
    }
    if (is_plugin_installed(plugin) && !is_built_in) {
        say(pages, place_said(plugin), TERMINAL_ROLE_TEXT_MUTED);
    }
}

static int choose_nothing(claude_pages *pages, page_texts *texts, const char *row, const char *key) {
    (void)pages, (void)texts, (void)row, (void)key;
    return 1;
}

const own_page OWN_PLUGIN_PAGE = {CLAUDE_PLUGIN_PAGE, ASKS(QUESTION_VERSION) | ASKS(QUESTION_PLUGINS), tell_plugin, choose_nothing, NULL, NULL};

/* The question before one is removed. */

static void tell_removing(claude_pages *pages, page_texts *texts) {
    runtime_pages_question question = SPISOR_INIT(runtime_pages_question);
    if (pages->work.id == NULL || pages->work.is_running) {
        pages->writer->back(pages->writer->context);
        return;
    }
    question.title = page_text_joined(texts, "Remove ", pages->work.name, "?", NULL);
    question.question = CLAUDE_LABEL " takes it off this computer, and what it keeps there may go with it. Switched off, it stays.";
    page_ask(pages, texts, &question, "remove it");
}

static int answer_removing(claude_pages *pages, page_texts *texts, const char *row, const char *key) {
    uint32_t reply = page_reply(pages, row, key);
    (void)texts;
    if (reply == RUNTIME_PAGES_ANSWER_NONE) {
        return 1;
    }
    pages->writer->back(pages->writer->context);
    return reply != RUNTIME_PAGES_ANSWER_YES || plugin_work_start(pages, NULL);
}

const own_page OWN_REMOVE_PLUGIN_PAGE = {REMOVE_PLUGIN_PAGE, 0, tell_removing, answer_removing, NULL, NULL};

/* The question before a marketplace runs something. */

static void tell_command(claude_pages *pages, page_texts *texts) {
    const cJSON *command = pages->work.command;
    const char *marketplace = json_text(command, "marketplace");
    runtime_pages_note notes[2] = {SPISOR_INIT(runtime_pages_note), SPISOR_INIT(runtime_pages_note)};
    runtime_pages_question question = SPISOR_INIT(runtime_pages_question);
    if (command == NULL) {
        pages->writer->back(pages->writer->context);
        return;
    }
    notes[0].text = json_text(command, "text");
    notes[0].role = TERMINAL_ROLE_ACCENT_TEXT;
    notes[1].text = "It runs on this computer, with all you may do there.";
    notes[1].role = TERMINAL_ROLE_TEXT_MUTED;
    question.title = "Run this?";
    question.question = page_text_joined(texts, plugin_work_purpose(pages, texts), ", ",
                                         marketplace == NULL ? "its marketplace" : page_text_joined(texts, "the marketplace ", marketplace, NULL),
                                         " wants to run:", NULL);
    question.notes = notes;
    question.note_count = 2;
    page_ask(pages, texts, &question, "run it");
}

static int answer_command(claude_pages *pages, page_texts *texts, const char *row, const char *key) {
    (void)texts;
    uint32_t reply = page_reply(pages, row, key);
    if (reply == RUNTIME_PAGES_ANSWER_NONE) {
        return 1;
    }
    int is_done = reply == RUNTIME_PAGES_ANSWER_NO || plugin_work_start(pages, json_text(pages->work.command, "agreement"));
    pages->writer->back(pages->writer->context);
    return is_done;
}

/** @implNote Left in any way but by a yes, the command is not asked about again until the change is. */
static void forget_command(claude_pages *pages) {
    cJSON_Delete(pages->work.command);
    pages->work.command = NULL;
    if (!pages->work.is_running) {
        pages_set_news(pages, CLAUDE_PLUGINS_PAGE, "Nothing was run, so nothing was changed.", TERMINAL_ROLE_TEXT);
    }
}

const own_page OWN_RUN_COMMAND_PAGE = {RUN_COMMAND_PAGE, 0, tell_command, answer_command, NULL, forget_command};

/* A new marketplace. */

#define ADDRESS_FIELD "address"
#define ADD_ROW "add"

static void tell_new_marketplace(claude_pages *pages, page_texts *texts) {
    terminal_field field = SPISOR_INIT(terminal_field);
    (void)texts;
    field.id = ADDRESS_FIELD;
    field.label = "Marketplace";
    field.kind = TERMINAL_KIND_TEXT;
    field.value = pages->marketplace == NULL ? "" : pages->marketplace;
    field.help = "Its address, owner/repository on GitHub, or a folder of yours.";
    pages->writer->title(pages->writer->context, "Add a marketplace", "");
    pages->writer->text(pages->writer->context,
                        "Its plugins can then be installed, and a plugin runs on this computer with all you may do there. "
                        "Add one only from somebody you trust.",
                        TERMINAL_ROLE_TEXT);
    pages->writer->field(pages->writer->context, &field);
    paint_gap(pages->writer);
    paint_plain_columns(pages->writer);
    paint_row(pages->writer, &(page_row){.id = ADD_ROW, .label = "Add it", .keys = {{PAGE_ENTER, "add"}}});
}

static int take_address(claude_pages *pages, const char *field, const char *value) {
    (void)field;
    spisor_memory_release(pages->marketplace);
    pages->marketplace = spisor_memory_duplicate_text(value);
    return pages->marketplace != NULL;
}

static int add_marketplace(claude_pages *pages, page_texts *texts, const char *row, const char *key) {
    const char *address = pages->marketplace;
    if (strcmp(row, ADD_ROW) != 0 || strcmp(key, PAGE_ENTER) != 0) {
        return 1;
    }
    if (address == NULL || address[strspn(address, " ")] == '\0') {
        pages_set_news(pages, MARKETPLACE_PAGE, "Type where the marketplace is first.", TERMINAL_ROLE_WARNING_TEXT);
        pages_stand(pages, ADDRESS_FIELD);
        return 1;
    }
    const char *name = page_text_taken(texts, shown_address(page_text_visible(texts, address)));
    int is_started = !texts->has_failed && plugin_work_plan(pages, PLUGIN_ADD_MARKETPLACE, address, NULL, name) &&
                     plugin_work_start(pages, NULL);
    pages->writer->back(pages->writer->context);
    return is_started;
}

static void forget_address(claude_pages *pages) {
    spisor_memory_release(pages->marketplace);
    pages->marketplace = NULL;
}

const own_page OWN_MARKETPLACE_PAGE = {MARKETPLACE_PAGE, 0, tell_new_marketplace, add_marketplace, take_address, forget_address};
