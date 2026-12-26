#include "register.h"

#include "claude.h"
#include "cli/refusal.h"
#include "entry.h"
#include "home.h"
#include "runtime/places.h"
#include "settled_changes.h"
#include "spisor/allocation.h"
#include "spisor/path.h"
#include "user_environment.h"

#define PLACES_REVISION 1
#define STARTER_FILE (IS_WINDOWS ? "spisor-boot.exe" : "spisor-boot")

/** Where the entry lies, and the program its hooks start. */
typedef struct entry_places {
    char *root;
    char *starter;
} entry_places;

static void free_places(entry_places *places) {
    spisor_memory_release(places->root);
    spisor_memory_release(places->starter);
}

static const char *own_id(const spisor_program *program) {
    return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(spisor_program_manifest(program), "id"));
}

static int lay_out(const runtime_places_answer *resolved, const char *id, entry_places *places) {
    const char *root[3] = {resolved->state, "entries", id};
    const char *starter[3] = {resolved->cache, "boot", STARTER_FILE};
    places->root = spisor_path_join(IS_WINDOWS, root, 3);
    places->starter = spisor_path_join(IS_WINDOWS, starter, 3);
    return places->root != NULL && places->starter != NULL;
}

/** Fills places, for free_places whatever is answered; 0 as claude_register. */
static int find_places(spisor_program *program, entry_places *places, cJSON **refusal) {
    const runtime_places_definition *service = spisor_program_service(program, "places", PLACES_REVISION, refusal);
    if (service == NULL) {
        return 0;
    }
    runtime_places_resolve_argument argument = SPISOR_INIT(runtime_places_resolve_argument);
    runtime_places_answer resolved = SPISOR_INIT(runtime_places_answer);
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    runtime_variable *variables =
        environment_variables(spisor_program_environment(program), &argument.environment_count);
    argument.environment = variables;
    spisor_status status = variables == NULL ? SPISOR_OUT_OF_MEMORY
                                             : service->resolve(service->context, &argument, &resolved, &why);
    int is_found = status == SPISOR_OK && lay_out(&resolved, own_id(program), places);
    if (why.detail != NULL) {
        *refusal = cli_refusal(&why.detail, 1, why.fix);
    }
    service->release_answer(service->context, &resolved);
    service->release_refusal(service->context, &why);
    spisor_memory_release(variables);
    return is_found;
}

/** Registers the program with home and the entry in places, without whose command it is of no use. */
static int register_entry(spisor_program *program, const char *home, const entry_places *places, cJSON **refusal) {
    settled_changes changes;
    cJSON *entry = claude_entry(home, places->root, places->starter, own_id(program));
    int is_registered = 0;
    if (entry != NULL && settled_changes_open(&changes, entry)) {
        spisor_program_registration registration = {home, 1, places->root, changes.settled, changes.count};
        is_registered = spisor_program_register(program, &registration, NULL, refusal);
        settled_changes_close(&changes);
    }
    cJSON_Delete(entry);
    return is_registered;
}

int claude_register(spisor_program *program, cJSON **refusal) {
    char *binary = NULL;
    entry_places places = {NULL, NULL};
    *refusal = NULL;
    if (!claude_find(program, &binary, refusal)) {
        return 0;
    }
    if (binary == NULL) {
        return spisor_program_report_missing(program, CLAUDE_LABEL " was not found on your PATH",
                                             "install " CLAUDE_LABEL ", then install this loader again", refusal);
    }
    spisor_memory_release(binary);
    char *home = claude_home(spisor_program_environment(program), refusal);
    int is_registered = home != NULL && find_places(program, &places, refusal) &&
                        register_entry(program, home, &places, refusal);
    free_places(&places);
    spisor_memory_release(home);
    return is_registered;
}
