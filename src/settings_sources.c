#include "settings_sources.h"

#include "find_claude.h"
#include "loader_id.h"
#include "program/environment.h"
#include "program/service_refusal.h"
#include "runtime/places.h"
#include "spisor/allocation.h"

#define REVISION 1

int find_portable_folder(spisor_program *program, char **portable, cJSON **refusal) {
    const runtime_places_definition *places = spisor_program_service(program, "places", REVISION, refusal);
    if (places == NULL) {
        return 0;
    }
    runtime_places_resolve_argument argument = SPISOR_INIT(runtime_places_resolve_argument);
    runtime_places_answer answer = SPISOR_INIT(runtime_places_answer);
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    runtime_variable *variables = spisor_program_variables(spisor_program_environment(program), &argument.environment_count);
    argument.environment = variables;
    spisor_status status = variables == NULL ? SPISOR_OUT_OF_MEMORY
                                             : places->resolve(places->context, &argument, &answer, &why);
    *portable = status == SPISOR_OK ? spisor_memory_duplicate_text(answer.portable) : NULL;
    *refusal = status == SPISOR_OK ? NULL : spisor_program_service_refusal(LOADER_COMMAND, status, &why);
    places->release_answer(places->context, &answer);
    places->release_refusal(places->context, &why);
    spisor_memory_release(variables);
    return *portable != NULL;
}

int settings_sources_find(spisor_program *program, settings_sources *sources, cJSON **refusal) {
    *refusal = NULL;
    *sources = (settings_sources){NULL, NULL, NULL, NULL};
    sources->settings = spisor_program_service(program, "settings", REVISION, refusal);
    sources->config = sources->settings == NULL ? NULL : spisor_program_service(program, "config", REVISION, refusal);
    if (sources->config == NULL) {
        return 0;
    }
    sources->home = spisor_program_find_home(program, CLAUDE_HOME_PLACES, CLAUDE_HOME_PLACE_COUNT, refusal);
    return sources->home != NULL && find_portable_folder(program, &sources->portable, refusal);
}

void settings_sources_end(settings_sources *sources) {
    spisor_memory_release(sources->home);
    spisor_memory_release(sources->portable);
}
