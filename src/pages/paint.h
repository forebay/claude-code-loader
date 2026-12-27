#ifndef PAGES_PAINT_H
#define PAGES_PAINT_H

#include "terminal/pages.h"

#define PAGE_ENTER "enter"
#define PAGE_ROW_CELLS 2
#define PAGE_ROW_KEYS 5

/** A row of at most PAGE_ROW_CELLS cells, a cell without a text being empty; keys end with one without a key. */
typedef struct page_row {
    /** NULL for a row that only tells. */
    const char *id;
    const char *label;
    terminal_cell cells[PAGE_ROW_CELLS];
    const char *about;
    terminal_key keys[PAGE_ROW_KEYS];
} page_row;

/** The columns of the rows that follow, of which the one at `going`, unless that is count, goes where the window is narrow. */
void paint_columns(const terminal_writer *writer, const char *const *labels, size_t count, size_t going);

void paint_row(const terminal_writer *writer, const page_row *row);

/** The gap before the next rows, which have columns of their own. */
void paint_gap(const terminal_writer *writer);

#endif
