#include "hook.h"

#include <string.h>

#include "hook_events.h"
#include "hook_input.h"
#include "now.h"
#include "program/program.h"
#include "sessions_seen.h"
#include "spisor/allocation.h"
#include "spisor/json_file.h"
#include "spisor/path.h"
#include "system.h"

#define INPUT_MILLISECONDS 1000

static cJSON *told_by_claude(void) {
    spisor_json_file_state state;
    char *text = hook_input(INPUT_MILLISECONDS);
    cJSON *told = text == NULL ? NULL : spisor_parse_json_text((const uint8_t *)text, strlen(text), &state);
    spisor_memory_release(text);
    return told;
}

/** The folder that is the program's own and goes when it is removed, freed; NULL when memory runs out. */
static char *own_folder(const spisor_program *program) {
    const char *id = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(spisor_program_manifest(program), "id"));
    const char *segments[3] = {spisor_program_state(program), "hosts", id};
    return spisor_path_join(IS_WINDOWS, segments, 3);
}

static void record_session(const spisor_program *program, const cJSON *told, int64_t started_at) {
    char *folder = own_folder(program);
    if (folder != NULL) {
        see_session(folder, told, started_at);
    }
    spisor_memory_release(folder);
}

void claude_hook(int count, char **arguments) {
    int64_t started_at = now_milliseconds();
    if (count == 0 || strcmp(arguments[0], HOOK_SESSION_START) != 0) {
        return;
    }
    cJSON *told = told_by_claude();
    cJSON *refusal = NULL;
    spisor_program *program = NULL;
    if (told != NULL && spisor_program_open(&program, 0, NULL, &refusal)) {
        record_session(program, told, started_at);
        spisor_program_close(program);
    }
    cJSON_Delete(refusal);
    cJSON_Delete(told);
}
