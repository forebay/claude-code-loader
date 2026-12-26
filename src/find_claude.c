#include "find_claude.h"

#include "application.h"
#include "claude.h"
#include "cli/refusal.h"
#include "program/environment.h"
#include "runtime/detect.h"
#include "spisor/allocation.h"
#include "spisor/file.h"

#define DETECT_REVISION 1

const spisor_program_home_place CLAUDE_HOME_PLACES[CLAUDE_HOME_PLACE_COUNT] = {
    {CLAUDE_HOME_OVERRIDE_VARIABLE, NULL, 0},
    {CLAUDE_HOME_VARIABLE, NULL, 0},
    {NULL, CLAUDE_HOME_FOLDER, 0},
    {NULL, CLAUDE_OTHER_HOME_FOLDER, 0},
};

/** Looks in the vendor's folder, which its installer may have put on the PATH of new terminals alone; 0 without memory. */
static int find_vendors(const cJSON *environment, char **binary) {
    char *path = vendors_binary(environment);
    spisor_file_presence presence = path == NULL ? SPISOR_FILE_MISSING : spisor_probe_file(path);
    *binary = presence == SPISOR_FILE_PRESENT ? path : NULL;
    if (*binary == NULL) {
        spisor_memory_release(path);
    }
    return presence != SPISOR_FILE_OUT_OF_MEMORY && (path != NULL || spisor_program_user_home(environment) == NULL);
}

int claude_find(spisor_program *program, char **binary, cJSON **refusal) {
    *binary = NULL;
    const runtime_detect_definition *detect = spisor_program_service(program, "detect", DETECT_REVISION, refusal);
    if (detect == NULL) {
        return 0;
    }
    runtime_detect_on_path_argument argument = SPISOR_INIT(runtime_detect_on_path_argument);
    runtime_detect_on_path_answer answer = SPISOR_INIT(runtime_detect_on_path_answer);
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    runtime_variable *variables =
        spisor_program_variables(spisor_program_environment(program), &argument.environment_count);
    argument.binary = CLAUDE_BINARY;
    argument.environment = variables;
    spisor_status status = variables == NULL ? SPISOR_OUT_OF_MEMORY
                                             : detect->on_path(detect->context, &argument, &answer, &why);
    if (status == SPISOR_OK) {
        *binary = spisor_memory_duplicate_text(answer.path);
    } else if (why.detail != NULL) {
        *refusal = cli_refusal(&why.detail, 1, why.fix);
    }
    detect->release_answer(detect->context, &answer);
    detect->release_refusal(detect->context, &why);
    spisor_memory_release(variables);
    return status == SPISOR_NONE ? find_vendors(spisor_program_environment(program), binary) : *binary != NULL;
}
