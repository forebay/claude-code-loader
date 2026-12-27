#ifndef PAGES_TABLE_H
#define PAGES_TABLE_H

#include <stddef.h>

#include "terminal/pages.h"

/** The pages one maker tells: those whose names begin with `prefix`, the empty one taking every name. */
typedef struct pages_part {
    const char *prefix;
    const terminal_program *program;
} pages_part;

#define MOST_PAGES_PARTS 4

/** What a terminal is given for the pages of several makers. Its parts are asked in their order. */
typedef struct pages_table {
    /** What `open` of the terminal takes; the table must stay where it is while the terminal is open. */
    terminal_program program;
    pages_part parts[MOST_PAGES_PARTS];
    size_t count;
    /** The part whose page was told last, NULL before the first. */
    const pages_part *shown;
} pages_table;

void pages_table_start(pages_table *table);

/** Adds part, whose texts and program are borrowed, behind those there are. */
void pages_table_add(pages_table *table, pages_part part);

#endif
