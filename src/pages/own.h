#ifndef PAGES_OWN_H
#define PAGES_OWN_H

/** @file What the files of `cc`'s own pages share. All of it is used on the thread of the terminal, but for `is_offer_new`. */

#include "pages/facts.h"
#include "pages/claude_pages.h"
#include "pages/questions.h"
#include "pages/texts.h"
#include "plugins.h"
#include "program/page_table.h"
#include "spisor/mutex.h"

/** The place in a slot's chain a page was opened for, as the user saw it then. */
typedef struct slot_place {
    /** The name of a tier, NULL for no place. */
    const char *slot;
    size_t at;
    /** Copies of the slot's `stored` and of the `doubt` shown with it. */
    cJSON *seen;
    char *doubt;
} slot_place;

/** A change of a plugin of Claude Code's (plugin_work.h). */
typedef struct plugin_work {
    plugin_change change;
    /** What a change names it by, NULL while none is planned, and where it is installed. */
    char *id;
    char *scope;
    char *name;
    /** What its marketplace wants to run first, as CLAUDE_PLUGIN_CHANGE has it, until the user was shown it; NULL for nothing. */
    cJSON *command;
    /** Whether it was started and its end was not told yet. */
    int is_running;
} plugin_work;

struct claude_pages {
    const claude_pages_place *place;
    const terminal_writer *writer;
    spisor_program_page_table table;
    terminal_program own;
    runtime_pages_handle *plugin_pages;
    forebay_pages_handle *provider_pages;
    forebay_pages_chooser chooser;
    page_facts facts;
    int are_facts_read;
    slot_place asked;
    page_questions questions;
    /** What the page of this name says of what the last key came to, and in which terminal_role; NULL for nothing. */
    const char *news_page;
    char *news;
    uint32_t news_role;
    /** Whether the user ran the command that installs or updates Claude Code, and whether it is looked for again since a key. */
    int has_run_command;
    int is_looking_for_application;
    /** Whether the page of the sessions shows those of the user's folder alone. */
    int is_this_folder_only;
    plugin_work work;
    /** The row of the plugin whose details are shown. */
    char *shown_plugin;
    /** The same of a server. */
    char *shown_server;
    /** The entries of claude_servers as they stood when the last check began, NULL before one. */
    cJSON *checked_entries;
    /** The rule of auto mode that is shown, and what becomes of what it is about. */
    cJSON *shown_rule;
    const char *shown_rule_kind;
    /** What was typed for the address of a new marketplace. */
    char *marketplace;
    /** The row the cursor is to stand on once a page is told, a static text or one of the page's slots; empty for none. */
    char stand[64];
    spisor_mutex lock;
    int is_offer_new;
};

/**
 * One of cc's own pages. A page that is told again, because an answer came, stays the page it was, since the keys of the user
 * are meant for that: only `chosen` opens or leaves one.
 */
typedef struct own_page {
    const char *name;
    /** What of Claude Code's own it shows, ASKS of each question. */
    unsigned asks;
    void (*tell)(claude_pages *pages, page_texts *texts);
    /** 0 when memory runs out. */
    int (*chosen)(claude_pages *pages, page_texts *texts, const char *row, const char *key);
    /** Takes what the user typed into field, 0 as above; NULL for a page without a field. */
    int (*filled)(claude_pages *pages, const char *field, const char *value);
    /** What ends with the page once it is left, NULL for nothing. */
    void (*left)(claude_pages *pages);
} own_page;

extern const own_page OWN_HOME_PAGE;
extern const own_page OWN_APPLICATION_PAGE;
extern const own_page OWN_MODELS_PAGE;
extern const own_page OWN_SESSIONS_PAGE;
extern const own_page OWN_PLUGINS_PAGE;
extern const own_page OWN_PLUGIN_PAGE;
extern const own_page OWN_REMOVE_PLUGIN_PAGE;
extern const own_page OWN_RUN_COMMAND_PAGE;
extern const own_page OWN_MARKETPLACE_PAGE;
extern const own_page OWN_SERVERS_PAGE;
extern const own_page OWN_SERVER_PAGE;
extern const own_page OWN_CHECK_SERVERS_PAGE;
extern const own_page OWN_TAKE_OUT_PAGE;
extern const own_page OWN_AUTO_MODE_PAGE;
extern const own_page OWN_RULE_PAGE;
extern const own_page OWN_GIVE_SONNET_PAGE;
extern const own_page OWN_LIMITS_PAGE;
extern const own_page OWN_SETTINGS_PAGE;
extern const own_page OWN_START_MODEL_PAGE;
extern const own_page OWN_START_MODE_PAGE;
extern const own_page OWN_BYPASS_PAGE;

/** The question before Claude Code is installed or updated. */
#define APPLICATION_PAGE "claude/get"

/** Whether Claude Code is missing or too old, so that the page has a command of its vendor's to offer. */
int is_application_offered(const claude_pages *pages);

/**
 * Has page, one of our names, say text beneath it until it is left or a key is pressed on it, instead of what was said before.
 *
 * @implNote News there is no memory for is lost, with nothing said in its place.
 */
void pages_set_news(claude_pages *pages, const char *page, const char *text, uint32_t role);

/** pages_set_news of refusal, NULL for memory that ran out. */
void pages_set_refusal(claude_pages *pages, page_texts *texts, const char *page, const cJSON *refusal);

/** Has the cursor stand on row once a page is told. */
void pages_stand(claude_pages *pages, const char *row);

/** Has the files read anew before the next page is told. */
void pages_read_again(claude_pages *pages);

/** What the user picked for the place the page of the models asked for; the status its chooser answers. */
spisor_status models_take_choice(claude_pages *pages, const forebay_pages_choice *choice);

void models_forget_place(claude_pages *pages);

/** Remembers the first place of the slot called name as it was told, for models_give_to_login; 0 when memory runs out. */
int models_remember_slot(claude_pages *pages, const char *name);

/** Puts the user's own login at the place remembered and has page say where that was not done; 0 when memory runs out. */
int models_give_to_login(claude_pages *pages, page_texts *texts, const char *page);

/** Has the cursor stand on the slot called name once the page of the models is told. */
void models_stand_on(claude_pages *pages, const char *name);

/** Whom auto mode asks for its check. */
terminal_cell auto_mode_said(const claude_pages *pages, page_texts *texts);

#endif
