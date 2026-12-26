#include "settled_changes.h"

#include <string.h>

#include "spisor/allocation.h"
#include "spisor/json_value.h"

#define MOST_KEYS 2

static const cJSON *member(const cJSON *object, const char *name) {
    return cJSON_GetObjectItemCaseSensitive(object, name);
}

static uint32_t kind_of(const cJSON *json) {
    const char *kind = cJSON_GetStringValue(member(json, "kind"));
    return strcmp(kind, "directory") == 0 ? RUNTIME_CHANGE_KIND_DIRECTORY
           : strcmp(kind, "file") == 0    ? RUNTIME_CHANGE_KIND_FILE
                                          : RUNTIME_CHANGE_KIND_JSON_KEY;
}

/** Fills change from json, its key in keys and its value in value; 0 when memory runs out. */
static int fill(runtime_change *change, const cJSON *json, const char **keys, spisor_value_tree *value) {
    const runtime_change empty_change = SPISOR_INIT(runtime_change);
    const spisor_value_tree empty_tree = SPISOR_INIT(spisor_value_tree);
    *change = empty_change;
    *value = empty_tree;
    change->kind = kind_of(json);
    change->path = cJSON_GetStringValue(member(json, "path"));
    change->content = cJSON_GetStringValue(member(json, "content"));
    if (change->kind != RUNTIME_CHANGE_KIND_JSON_KEY) {
        return 1;
    }
    const cJSON *name;
    cJSON_ArrayForEach(name, member(json, "key")) {
        keys[change->key_count++] = name->valuestring;
    }
    change->file = cJSON_GetStringValue(member(json, "file"));
    change->key = keys;
    change->create = 1;
    change->value = &value->root;
    return spisor_value_of_json(member(json, "value"), value) == SPISOR_OK;
}

int settled_changes_open(settled_changes *changes, const cJSON *entry) {
    size_t most = (size_t)cJSON_GetArraySize(entry);
    memset(changes, 0, sizeof *changes);
    changes->settled = spisor_memory_allocate_zeroed(most, sizeof *changes->settled);
    changes->changes = spisor_memory_allocate_zeroed(most, sizeof *changes->changes);
    changes->values = spisor_memory_allocate_zeroed(most, sizeof *changes->values);
    changes->keys = spisor_memory_allocate_zeroed(most * MOST_KEYS, sizeof *changes->keys);
    int is_whole = changes->settled != NULL && changes->changes != NULL && changes->values != NULL &&
                   changes->keys != NULL;
    const cJSON *json = is_whole ? entry->child : NULL;
    for (; is_whole && json != NULL; json = json->next) {
        size_t index = changes->count++;
        changes->settled[index].change = &changes->changes[index];
        is_whole = fill(&changes->changes[index], json, changes->keys + index * MOST_KEYS, &changes->values[index]);
    }
    if (!is_whole) {
        settled_changes_close(changes);
    }
    return is_whole;
}

void settled_changes_close(settled_changes *changes) {
    for (size_t index = 0; index < changes->count; index++) {
        spisor_value_release(&changes->values[index]);
    }
    spisor_memory_release(changes->settled);
    spisor_memory_release(changes->changes);
    spisor_memory_release(changes->values);
    spisor_memory_release((void *)changes->keys);
    memset(changes, 0, sizeof *changes);
}
