#ifndef PAGES_PAINT_H
#define PAGES_PAINT_H

#include "terminal/pages.h"

#define PAGE_ENTER "enter"
#define PAGE_ROW_CELLS 3
#define PAGE_ROW_KEYS 5

/** A row of at most PAGE_ROW_CELLS cells, a cell without a text being empty; keys end with one without a key. */
typedef struct page_row {
    /** NULL for a row that only tells, whose keys are left out. */
    const char *id;
    const char *label;
    terminal_cell cells[PAGE_ROW_CELLS];
    const char *about;
    terminal_key keys[PAGE_ROW_KEYS];
} page_row;

/** A column of the rows that follow. Where the window is narrow the one of the highest `rank` goes, one of 0 never. */
typedef struct page_column {
    const char *label;
    uint32_t rank;
} page_column;

void paint_columns(const terminal_writer *writer, const page_column *columns, size_t count);

/** The two columns, without a label, of rows that say one thing each. */
void paint_plain_columns(const terminal_writer *writer);

void paint_row(const terminal_writer *writer, const page_row *row);

/** The gap before the next rows, which have columns of their own. */
void paint_gap(const terminal_writer *writer);

/** A page whose thing is not there any more, by text, which the user leaves themselves. */
void paint_gone(const terminal_writer *writer, const char *title, const char *text);

#endif
