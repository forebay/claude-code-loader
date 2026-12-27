#ifndef OPEN_PAGES_H
#define OPEN_PAGES_H

#include "cJSON.h"
#include "program/program.h"

typedef enum pages_outcome {
    PAGES_SHOWN,
    /** Nobody would see them: there is no terminal, it cannot be drawn on, or the user chose no library that draws. */
    PAGES_UNSEEN,
    PAGES_FAILED
} pages_outcome;

/**
 * How the pages ended: with `code`, or for Claude Code to be started with `words`, an array of texts, NULL for not at all, in
 * `folder`, NULL for the user's.
 */
typedef struct pages_ending {
    int code;
    cJSON *words;
    char *folder;
} pages_ending;

/** Frees what ending holds. */
void pages_ending_free(pages_ending *ending);

/**
 * Shows the pages of program, `page` first, until the user leaves them. Everything of them is closed when it returns, so the
 * terminal and its signals are free. *refusal is set when it failed, or NULL then when memory ran out.
 */
pages_outcome claude_show_pages(spisor_program *program, const char *page, pages_ending *ending, cJSON **refusal);

#endif
