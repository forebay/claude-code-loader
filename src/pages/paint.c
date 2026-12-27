#include "pages/paint.h"

#include "spisor/definition.h"

void paint_columns(const terminal_writer *writer, const char *const *labels, size_t count, size_t going) {
    for (size_t index = 0; index < count; index++) {
        terminal_column column = SPISOR_INIT(terminal_column);
        column.label = labels[index];
        column.rank = index == going;
        writer->column(writer->context, &column);
    }
}

void paint_row(const terminal_writer *writer, const page_row *row) {
    terminal_row painted = SPISOR_INIT(terminal_row);
    terminal_cell cells[PAGE_ROW_CELLS];
    for (size_t index = 0; index < PAGE_ROW_CELLS; index++) {
        int is_filled = row->cells[index].text != NULL;
        cells[index] = is_filled ? row->cells[index] : (terminal_cell){"", TERMINAL_ROLE_TEXT};
        painted.cell_count = is_filled ? index + 1 : painted.cell_count;
    }
    while (painted.key_count < PAGE_ROW_KEYS && row->keys[painted.key_count].key != NULL) {
        painted.key_count++;
    }
    painted.id = row->id;
    painted.label = row->label;
    painted.cells = painted.cell_count == 0 ? NULL : cells;
    painted.about = row->about;
    painted.keys = painted.key_count == 0 ? NULL : row->keys;
    writer->row(writer->context, &painted);
}

void paint_gap(const terminal_writer *writer) {
    writer->heading(writer->context, "");
}
