#ifndef SETTLED_CHANGES_H
#define SETTLED_CHANGES_H

#include <stddef.h>

#include "cJSON.h"
#include "runtime/changes.h"
#include "spisor/value.h"

/** An entry as the runtime settles it, `settled` holding `count` changes that borrow the texts of the JSON. */
typedef struct settled_changes {
    runtime_settled_change *settled;
    size_t count;
    runtime_change *changes;
    spisor_value_tree *values;
    const char **keys;
} settled_changes;

/** Fills changes from entry, what claude_entry answers, which has to outlive it; 0 when memory runs out. */
int settled_changes_open(settled_changes *changes, const cJSON *entry);

void settled_changes_close(settled_changes *changes);

#endif
