#include "pages/own.h"

#include <stdio.h>
#include <string.h>

#include "loader_id.h"
#include "pages/plugin_work.h"
#include "pages/server_rows.h"
#include "program/environment.h"
#include "program/service_refusal.h"
#include "spisor/allocation.h"
#include "spisor/definition.h"

static const own_page *const OWN_PAGES[] = {&OWN_HOME_PAGE, &OWN_APPLICATION_PAGE, &OWN_MODELS_PAGE,
                                          &OWN_TAKE_OUT_PAGE, &OWN_SESSIONS_PAGE, &OWN_PLUGINS_PAGE,
                                          &OWN_PLUGIN_PAGE, &OWN_REMOVE_PLUGIN_PAGE, &OWN_RUN_COMMAND_PAGE,
                                          &OWN_MARKETPLACE_PAGE, &OWN_SERVERS_PAGE, &OWN_SERVER_PAGE,
                                          &OWN_CHECK_SERVERS_PAGE, &OWN_AUTO_MODE_PAGE, &OWN_RULE_PAGE,
                                          &OWN_GIVE_SONNET_PAGE, &OWN_SETTINGS_PAGE, &OWN_START_MODEL_PAGE,
                                          &OWN_START_MODE_PAGE, &OWN_BYPASS_PAGE, &OWN_LIMITS_PAGE};

/** @implNote Every page of ours has a name of its own here, so a name none of them has is a fault of this program. */
static const own_page *page_named(const char *name) {
    for (size_t index = 0; index < sizeof OWN_PAGES / sizeof *OWN_PAGES; index++) {
        if (strcmp(OWN_PAGES[index]->name, name) == 0) {
            return OWN_PAGES[index];
        }
    }
    return NULL;
}

void pages_read_again(claude_pages *pages) {
    pages->are_facts_read = 0;
}

static void forget_news(claude_pages *pages) {
    spisor_memory_release(pages->news);
    pages->news = NULL;
}

static int has_news(const claude_pages *pages, const char *name) {
    return pages->news != NULL && strcmp(pages->news_page, name) == 0;
}

void pages_set_news(claude_pages *pages, const char *page, const char *text, uint32_t role) {
    forget_news(pages);
    pages->news = spisor_memory_duplicate_text(text);
    pages->news_page = page;
    pages->news_role = role;
}

void pages_set_refusal(claude_pages *pages, page_texts *texts, const char *page, const cJSON *refusal) {
    pages_set_news(pages, page, page_text_of_refusal(texts, refusal), TERMINAL_ROLE_DANGER_TEXT);
}

void pages_stand(claude_pages *pages, const char *row) {
    snprintf(pages->stand, sizeof pages->stand, "%s", row);
}

static int take_offer_news(claude_pages *pages) {
    spisor_mutex_lock(&pages->lock);
    int is_new = pages->is_offer_new;
    pages->is_offer_new = 0;
    spisor_mutex_unlock(&pages->lock);
    return is_new;
}

/** Whether the page shown last was somebody else's, which may have changed what ours tell. */
static int is_back_from_others(const claude_pages *pages) {
    return pages->table.shown != NULL && pages->table.shown->program != &pages->own;
}

/** Reads the files where they may tell something else by now; 0 when memory runs out. */
static int bring_facts(claude_pages *pages) {
    int is_new = take_offer_news(pages);
    if (is_new || is_back_from_others(pages) || !pages->are_facts_read) {
        pages->are_facts_read = page_facts_read(&pages->facts, pages->place, pages->provider_pages);
    }
    return pages->are_facts_read;
}

static void tell_news(const claude_pages *pages, const char *name) {
    if (has_news(pages, name)) {
        pages->writer->status(pages->writer->context, pages->news, pages->news_role);
    }
}

static int ask_and_look(claude_pages *pages, const own_page *page) {
    const page_facts *facts = &pages->facts;
    return page_questions_bring(&pages->questions, facts->binary, facts->search_refusal != NULL, page->asks);
}

/**
 * Has what the page asks brought, and a change that ended told on it; 0 when memory runs out.
 *
 * @implNote The files are read again once a check ended, since it counts only for entries that stood there all the while.
 */
static int bring_answers(claude_pages *pages, page_texts *texts, const own_page *page) {
    int was_checking = are_servers_being_checked(pages);
    int is_check_due = pages->questions.is_due[QUESTION_SERVER_CHECK] && (page->asks & ASKS(QUESTION_SERVER_CHECK)) != 0;
    int is_brought = (!is_check_due || remember_checked_servers(pages)) && ask_and_look(pages, page);
    if (is_brought && plugin_work_settle(pages, texts, page->name)) {
        is_brought = ask_and_look(pages, page);
    }
    if (is_brought && was_checking && !are_servers_being_checked(pages)) {
        pages_read_again(pages);
        is_brought = bring_facts(pages);
    }
    if (is_brought && !page_facts_take_login(&pages->facts, pages->place, page_answer(&pages->questions, QUESTION_LOGIN))) {
        pages_read_again(pages);
        is_brought = 0;
    }
    return is_brought && !texts->has_failed;
}

static spisor_status tell(void *context, const char *name) {
    claude_pages *pages = context;
    const own_page *page = page_named(name);
    page_texts texts = {NULL, 0};
    if (page == NULL) {
        return SPISOR_MALFORMED;
    }
    if (!bring_facts(pages) || !bring_answers(pages, &texts, page)) {
        page_texts_end(&texts);
        return SPISOR_OUT_OF_MEMORY;
    }
    page->tell(pages, &texts);
    tell_news(pages, page->name);
    if (pages->stand[0] != '\0') {
        pages->writer->stand(pages->writer->context, pages->stand);
        pages->stand[0] = '\0';
    }
    spisor_status status = texts.has_failed ? SPISOR_OUT_OF_MEMORY : SPISOR_OK;
    page_texts_end(&texts);
    return status;
}

static spisor_status chosen(void *context, const char *name, const char *row, const char *key) {
    claude_pages *pages = context;
    const own_page *page = page_named(name);
    page_texts texts = {NULL, 0};
    if (page == NULL) {
        return SPISOR_MALFORMED;
    }
    if (has_news(pages, name)) {
        forget_news(pages);
    }
    int is_done = page->chosen(pages, &texts, row, key) && !texts.has_failed;
    page_texts_end(&texts);
    return is_done ? SPISOR_OK : SPISOR_OUT_OF_MEMORY;
}

static spisor_status filled(void *context, const char *name, const char *field, const char *value) {
    const own_page *page = page_named(name);
    if (page == NULL || page->filled == NULL) {
        return SPISOR_MALFORMED;
    }
    return page->filled(context, field, value) ? SPISOR_OK : SPISOR_OUT_OF_MEMORY;
}

static spisor_status left(void *context, const char *name) {
    claude_pages *pages = context;
    const own_page *page = page_named(name);
    if (has_news(pages, name)) {
        forget_news(pages);
    }
    if (page != NULL && page->left != NULL) {
        page->left(pages);
    }
    return SPISOR_OK;
}

/** @implNote None of our pages has an area. */
static spisor_status draw(void *context, const char *name, const char *area, uint32_t columns, uint32_t lines) {
    (void)context, (void)name, (void)area, (void)columns, (void)lines;
    return SPISOR_OK;
}

static spisor_status take_choice(void *context, const forebay_pages_choice *choice) {
    return models_take_choice(context, choice);
}

/** @implNote Told on any thread, so the files are left to the one that draws. */
static spisor_status take_changed_offers(void *context) {
    claude_pages *pages = context;
    spisor_mutex_lock(&pages->lock);
    pages->is_offer_new = 1;
    spisor_mutex_unlock(&pages->lock);
    return pages->writer->changed(pages->writer->context);
}

/** @implNote Told on the thread of a question; what came of it is looked at when the page is told. */
static void take_answer(void *context) {
    const claude_pages *pages = context;
    pages->writer->changed(pages->writer->context);
}

claude_pages *claude_pages_make(const claude_pages_place *place) {
    claude_pages *pages = spisor_memory_allocate_zeroed(1, sizeof *pages);
    if (pages == NULL) {
        return NULL;
    }
    pages->place = place;
    pages->lock = (spisor_mutex)SPISOR_MUTEX_INIT;
    pages->own = (terminal_program){(uint32_t)sizeof pages->own, pages, tell, chosen, filled, left, draw};
    pages->chooser = (forebay_pages_chooser){(uint32_t)sizeof pages->chooser, pages, take_choice, take_changed_offers};
    spisor_program_start_page_table(&pages->table);
    page_questions_start(&pages->questions, place->session, pages, take_answer);
    return pages;
}

const terminal_program *claude_pages_program(const claude_pages *pages) {
    return &pages->table.program;
}

static spisor_status open_plugin_pages(claude_pages *pages, const runtime_variable *variables, size_t count, cJSON **refusal) {
    const runtime_pages_definition *definition = pages->place->plugin_pages;
    const terminal_program *program = NULL;
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    runtime_pages_open_argument argument = SPISOR_INIT(runtime_pages_open_argument);
    argument.writer = pages->writer;
    argument.prefix = PLUGIN_PAGES;
    argument.environment = variables;
    argument.environment_count = count;
    argument.host_id = pages->place->session->loader_id;
    spisor_status status = definition->open(definition->context, &argument, &pages->plugin_pages, &program, &why);
    *refusal = status == SPISOR_OK ? NULL : spisor_program_service_refusal(LOADER_COMMAND, status, &why);
    definition->release_refusal(definition->context, &why);
    spisor_program_add_page_part(&pages->table, (spisor_program_page_part){PLUGIN_PAGES, program});
    return status;
}

static spisor_status open_provider_pages(claude_pages *pages, const runtime_variable *variables, size_t count, cJSON **refusal) {
    const claude_pages_place *place = pages->place;
    const forebay_pages_definition *definition = place->provider_pages;
    const terminal_program *program = NULL;
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    forebay_pages_open_argument argument = SPISOR_INIT(forebay_pages_open_argument);
    argument.writer = pages->writer;
    argument.prefix = PROVIDER_PAGES;
    argument.environment = variables;
    argument.environment_count = count;
    argument.host_id = place->session->loader_id;
    argument.plugin_pages = PLUGIN_PAGES;
    argument.chooser = &pages->chooser;
    argument.ui = place->ui;
    argument.processes = place->processes;
    argument.places = place->places;
    spisor_status status = definition->open(definition->context, &argument, &pages->provider_pages, &program, &why);
    *refusal = status == SPISOR_OK ? NULL : spisor_program_service_refusal(LOADER_COMMAND, status, &why);
    definition->release_refusal(definition->context, &why);
    spisor_program_add_page_part(&pages->table, (spisor_program_page_part){PROVIDER_PAGES, program});
    return status;
}

int claude_pages_open(claude_pages *pages, const terminal_writer *writer, cJSON **refusal) {
    size_t count = 0;
    runtime_variable *variables = spisor_program_variables(pages->place->session->environment, &count);
    pages->writer = writer;
    *refusal = NULL;
    int is_open = variables != NULL && open_plugin_pages(pages, variables, count, refusal) == SPISOR_OK &&
                  open_provider_pages(pages, variables, count, refusal) == SPISOR_OK;
    spisor_program_add_page_part(&pages->table, (spisor_program_page_part){"", &pages->own});
    spisor_memory_release(variables);
    return is_open;
}

void claude_pages_close(claude_pages *pages, unsigned patience_milliseconds) {
    if (pages == NULL) {
        return;
    }
    const claude_pages_place *place = pages->place;
    place->provider_pages->close(place->provider_pages->context, pages->provider_pages);
    if (pages->plugin_pages != NULL) {
        place->plugin_pages->close(place->plugin_pages->context, pages->plugin_pages);
    }
    plugin_work_finish(pages, patience_milliseconds);
    plugin_work_forget(pages);
    spisor_memory_release(pages->shown_plugin);
    spisor_memory_release(pages->shown_server);
    cJSON_Delete(pages->checked_entries);
    cJSON_Delete(pages->shown_rule);
    spisor_memory_release(pages->marketplace);
    page_questions_end(&pages->questions);
    page_facts_end(&pages->facts, place);
    models_forget_place(pages);
    forget_news(pages);
    spisor_memory_release(pages);
}
