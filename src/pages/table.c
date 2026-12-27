#include "pages/table.h"

#include <string.h>

static const pages_part *part_of(const pages_table *table, const char *page) {
    for (size_t index = 0; index < table->count; index++) {
        const pages_part *part = &table->parts[index];
        if (strncmp(page, part->prefix, strlen(part->prefix)) == 0) {
            return part;
        }
    }
    return NULL;
}

static spisor_status tell(void *context, const char *page) {
    pages_table *table = context;
    const pages_part *part = part_of(table, page);
    if (part == NULL) {
        return SPISOR_MALFORMED;
    }
    spisor_status status = part->program->tell(part->program->context, page);
    table->shown = part;
    return status;
}

static spisor_status chosen(void *context, const char *page, const char *row, const char *key) {
    const pages_part *part = part_of(context, page);
    return part == NULL ? SPISOR_MALFORMED : part->program->chosen(part->program->context, page, row, key);
}

static spisor_status filled(void *context, const char *page, const char *field, const char *value) {
    const pages_part *part = part_of(context, page);
    return part == NULL ? SPISOR_MALFORMED : part->program->filled(part->program->context, page, field, value);
}

static spisor_status left(void *context, const char *page) {
    const pages_part *part = part_of(context, page);
    return part == NULL ? SPISOR_MALFORMED : part->program->left(part->program->context, page);
}

static spisor_status draw(void *context, const char *page, const char *area, uint32_t columns, uint32_t lines) {
    const pages_part *part = part_of(context, page);
    return part == NULL ? SPISOR_MALFORMED : part->program->draw(part->program->context, page, area, columns, lines);
}

void pages_table_start(pages_table *table) {
    memset(table, 0, sizeof *table);
    table->program = (terminal_program){(uint32_t)sizeof table->program, table, tell, chosen, filled, left, draw};
}

void pages_table_add(pages_table *table, pages_part part) {
    if (table->count < MOST_PAGES_PARTS) {
        table->parts[table->count++] = part;
    }
}
