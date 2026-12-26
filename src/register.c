#include "register.h"

#include "claude.h"
#include "entry.h"
#include "find_claude.h"
#include "program/cache_files.h"
#include "settled_changes.h"
#include "spisor/allocation.h"
#include "spisor/path.h"
#include "system.h"

static const char *own_id(const spisor_program *program) {
    return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(spisor_program_manifest(program), "id"));
}

/** The folder of the entry, freed; NULL when memory runs out. */
static char *entry_root(const spisor_program *program) {
    const char *segments[3] = {spisor_program_state(program), "entries", own_id(program)};
    return spisor_path_join(IS_WINDOWS, segments, 3);
}

/** Registers the program with home and the entry in root, without whose command it is of no use. */
static int register_entry(spisor_program *program, const char *home, const char *root, cJSON **refusal) {
    settled_changes changes;
    char *starter = spisor_program_starter(spisor_program_cache(program));
    cJSON *entry = starter == NULL ? NULL : claude_entry(home, root, starter, own_id(program));
    int is_registered = 0;
    if (entry != NULL && settled_changes_open(&changes, entry)) {
        spisor_program_registration registration = {home, 1, root, changes.settled, changes.count};
        is_registered = spisor_program_register(program, &registration, NULL, refusal);
        settled_changes_close(&changes);
    }
    cJSON_Delete(entry);
    spisor_memory_release(starter);
    return is_registered;
}

int claude_register(spisor_program *program, cJSON **refusal) {
    char *binary = NULL;
    *refusal = NULL;
    if (!claude_find(program, &binary, refusal)) {
        return 0;
    }
    if (binary == NULL) {
        return spisor_program_report_missing(program, CLAUDE_LABEL " was not found on your PATH",
                                             "install " CLAUDE_LABEL ", then install this loader again", refusal);
    }
    spisor_memory_release(binary);
    char *home = spisor_program_find_home(program, CLAUDE_HOME_PLACES, CLAUDE_HOME_PLACE_COUNT, refusal);
    char *root = home == NULL ? NULL : entry_root(program);
    int is_registered = root != NULL && register_entry(program, home, root, refusal);
    spisor_memory_release(root);
    spisor_memory_release(home);
    return is_registered;
}
