#include "settings_sources.h"

#include "find_claude.h"
#include "loader_id.h"
#include "program/portable.h"
#include "spisor/allocation.h"

#define REVISION 1

int settings_sources_find(spisor_program *program, settings_sources *sources, cJSON **refusal) {
    *refusal = NULL;
    *sources = (settings_sources){NULL, NULL, NULL, NULL};
    sources->settings = spisor_program_service(program, "settings", REVISION, refusal);
    sources->config = sources->settings == NULL ? NULL : spisor_program_service(program, "config", REVISION, refusal);
    if (sources->config == NULL) {
        return 0;
    }
    sources->home = spisor_program_find_home(program, CLAUDE_HOME_PLACES, CLAUDE_HOME_PLACE_COUNT, refusal);
    return sources->home != NULL && spisor_program_find_portable(program, LOADER_COMMAND, &sources->portable, refusal);
}

void settings_sources_end(settings_sources *sources) {
    spisor_memory_release(sources->home);
    spisor_memory_release(sources->portable);
}
