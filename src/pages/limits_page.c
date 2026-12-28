#include "pages/own.h"

#include <string.h>

#include "now.h"
#include "pages/limit_rows.h"
#include "pages/paint.h"

#define ACCOUNTS_ROW "accounts"
#define AGAIN_KEY "r"

static void say(const claude_pages *pages, const char *text, uint32_t role) {
    pages->writer->text(pages->writer->context, text, role);
}

/** Tells every limit that came, and answers whether one of them is that of a model. */
static int tell_bars(const claude_pages *pages, page_texts *texts) {
    const usage_limits *limits = &pages->facts.limits;
    int64_t now = now_milliseconds();
    int has_model = 0;
    for (size_t index = 0; index < limits->count; index++) {
        terminal_bar bar = limit_bar(texts, &limits->list[index], now);
        pages->writer->bar(pages->writer->context, &bar);
        has_model = has_model || limits->list[index].window == NULL;
    }
    return has_model;
}

static const char *fault_said(limits_state state) {
    return state == LIMITS_DAMAGED ? "The kept numbers are damaged. The next answer writes them anew."
           : state == LIMITS_OF_ANOTHER_VERSION
               ? "Another version of forebay wrote the kept numbers, so they cannot be read here."
               : "The kept numbers cannot be read.";
}

static void tell_login(const claude_pages *pages, page_texts *texts) {
    limits_state state = pages->facts.limits.state;
    say(pages, "Your Claude login, the one that answered last:", TERMINAL_ROLE_TEXT);
    if (state == LIMITS_UNKNOWN) {
        say(pages, "No number yet. It comes with the first answer of a session.", TERMINAL_ROLE_TEXT_MUTED);
        return;
    }
    if (state != LIMITS_TOLD) {
        say(pages, fault_said(state), TERMINAL_ROLE_WARNING_TEXT);
        return;
    }
    int has_model = tell_bars(pages, texts);
    say(pages, "The numbers of `/usage`, as Anthropic told them with that answer. cc counts nothing itself and asks nobody "
               "for them: the next answer brings new ones.", TERMINAL_ROLE_TEXT_MUTED);
    if (pages->facts.limits.is_cut) {
        say(pages, "More limits were told than are read here, so the rest is left out.", TERMINAL_ROLE_WARNING_TEXT);
    }
    if (has_model) {
        say(pages, "Claude does not tell which model has a week of its own.", TERMINAL_ROLE_TEXT_MUTED);
    }
}

static void tell(claude_pages *pages, page_texts *texts) {
    pages->writer->title(pages->writer->context, "Limits", "");
    tell_login(pages, texts);
    paint_gap(pages->writer);
    paint_plain_columns(pages->writer);
    paint_row(pages->writer, &(page_row){.id = ACCOUNTS_ROW,
                                         .label = "Providers",
                                         .cells = {{"limits stand with the accounts", TERMINAL_ROLE_TEXT}},
                                         .keys = {{PAGE_ENTER, "open"}}});
    pages->writer->key(pages->writer->context, AGAIN_KEY, "look again");
}

/** @implNote Looking again reads the files alone: nothing is asked for a limit. */
static int chosen(claude_pages *pages, page_texts *texts, const char *row, const char *key) {
    (void)texts;
    if (strcmp(key, AGAIN_KEY) == 0) {
        pages_read_again(pages);
    } else if (strcmp(key, PAGE_ENTER) == 0 && strcmp(row, ACCOUNTS_ROW) == 0) {
        pages->writer->go(pages->writer->context, PROVIDER_PAGES "accounts");
    }
    return 1;
}

const own_page OWN_LIMITS_PAGE = {LIMITS_PAGE, 0, tell, chosen, NULL, NULL};
