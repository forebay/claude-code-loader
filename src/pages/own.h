#ifndef PAGES_OWN_H
#define PAGES_OWN_H

/** @file What the files of `cc`'s own pages share. All of it is used on the thread of the terminal, but for `is_offer_new`. */

#include "pages/facts.h"
#include "pages/claude_pages.h"
#include "pages/table.h"
#include "pages/texts.h"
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

struct claude_pages {
    const claude_pages_place *place;
    const terminal_writer *writer;
    pages_table table;
    terminal_program own;
    runtime_pages_handle *plugin_pages;
    forebay_pages_handle *provider_pages;
    forebay_pages_chooser chooser;
    page_facts facts;
    int are_facts_read;
    slot_place asked;
    /** What the page of the models says of the last change, and in which terminal_role; NULL for nothing. */
    char *news;
    uint32_t news_role;
    /** The row the cursor is to stand on once a page is told, a static text or one of the page's slots; empty for none. */
    char stand[64];
    spisor_mutex lock;
    int is_offer_new;
};

/** One of cc's own pages. */
typedef struct own_page {
    const char *name;
    void (*tell)(claude_pages *pages, page_texts *texts);
    /** 0 when memory runs out. */
    int (*chosen)(claude_pages *pages, page_texts *texts, const char *row, const char *key);
} own_page;

extern const own_page OWN_HOME_PAGE;
extern const own_page OWN_MODELS_PAGE;
extern const own_page OWN_TAKE_OUT_PAGE;

/** Has the files read anew before the next page is told. */
void pages_read_again(claude_pages *pages);

/** What the user picked for the place the page of the models asked for; the status its chooser answers. */
spisor_status models_take_choice(claude_pages *pages, const forebay_pages_choice *choice);

void models_forget_place(claude_pages *pages);

#endif
