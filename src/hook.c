#include "hook.h"

#include <stdio.h>
#include <string.h>

#include "hook_events.h"
#include "hook_input.h"
#include "hook_limit.h"
#include "loader_id.h"
#include "now.h"
#include "process_environment.h"
#include "program/environment.h"
#include "runtime/places.h"
#include "sessions_seen.h"
#include "spisor/allocation.h"
#include "spisor/json_file.h"
#include "spisor/path.h"
#include "system.h"
#include "told_at_launch.h"

#define INPUT_MILLISECONDS 1000
#define LIMIT_MILLISECONDS 2000

static cJSON *told_by_claude(void) {
    spisor_json_file_state state;
    char *text = hook_input(INPUT_MILLISECONDS);
    cJSON *told = text == NULL ? NULL : spisor_parse_json_text((const uint8_t *)text, strlen(text), &state);
    spisor_memory_release(text);
    return told;
}

/** The folder that is the program's own and goes when it is removed, freed; NULL when it is not known. */
static char *own_folder(const cJSON *environment) {
    const runtime_places_definition *places = runtime_places_definition_of();
    runtime_places_resolve_argument argument = SPISOR_INIT(runtime_places_resolve_argument);
    runtime_places_answer answer = SPISOR_INIT(runtime_places_answer);
    runtime_variable *variables = spisor_program_variables(environment, &argument.environment_count);
    argument.environment = variables;
    int is_known = variables != NULL && places->resolve(places->context, &argument, &answer, NULL) == SPISOR_OK;
    const char *segments[3] = {answer.state, "hosts", LOADER_ID};
    char *folder = is_known ? spisor_path_join(IS_WINDOWS, segments, 3) : NULL;
    places->release_answer(places->context, &answer);
    spisor_memory_release(variables);
    return folder;
}

/** @implNote Opens no library: a session waits for this, and it needs none of them. */
static void record_session(const cJSON *told, int64_t started_at) {
    cJSON *environment = spisor_process_environment();
    char *folder = environment == NULL ? NULL : own_folder(environment);
    if (folder != NULL) {
        see_session(folder, told, started_at);
    }
    spisor_memory_release(folder);
    cJSON_Delete(environment);
}

static void take_session(void) {
    int64_t started_at = now_milliseconds();
    cJSON *told = told_by_claude();
    if (told != NULL) {
        record_session(told, started_at);
    }
    cJSON_Delete(told);
}

static void tell_again(void) {
    cJSON *environment = spisor_process_environment();
    char *answer = environment == NULL ? NULL : told_at_launch(environment);
    if (answer != NULL) {
        fputs(answer, stdout);
        fflush(stdout);
    }
    cJSON_free(answer);
    cJSON_Delete(environment);
}

void claude_hook(int count, char **arguments) {
    const char *event = count == 0 ? "" : arguments[0];
    int is_start = strcmp(event, HOOK_SESSION_START) == 0;
    if (!is_start && strcmp(event, HOOK_TOLD_AT_LAUNCH) != 0) {
        return;
    }
    end_silently_after(LIMIT_MILLISECONDS);
    if (is_start) {
        take_session();
    } else {
        tell_again();
    }
}
