#ifndef OPEN_PAGES_H
#define OPEN_PAGES_H

#include "cJSON.h"
#include "program/pages.h"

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
 * Shows the pages of program, `page` first, until the user leaves them. *ending is freed with pages_ending_free, and
 * *refusal is set when they failed, or NULL then when memory ran out.
 */
spisor_program_pages_outcome claude_show_pages(spisor_program *program, const char *page, pages_ending *ending, cJSON **refusal);

#endif
