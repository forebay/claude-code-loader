#include "home.h"

#include "claude.h"
#include "cli/refusal.h"
#include "folder.h"
#include "runtime/detect.h"
#include "spisor/allocation.h"
#include "spisor/path.h"
#include "user_environment.h"

#define DETECT_REVISION 1

/** A variable that names Claude Code's folder, and what to do when it names none. */
typedef struct home_variable {
    const char *name;
    const char *fix;
} home_variable;

static const home_variable VARIABLES[] = {
    {CLAUDE_HOME_OVERRIDE_VARIABLE, "set " CLAUDE_HOME_OVERRIDE_VARIABLE " to an absolute path, or unset it"},
    {CLAUDE_HOME_VARIABLE, "set " CLAUDE_HOME_VARIABLE " to an absolute path, or unset it"},
};

static cJSON *relative_refusal(const home_variable *variable, const char *value) {
    const char *message[4] = {variable->name, " is \"", value, "\", which is a relative path"};
    return cli_refusal(message, 4, variable->fix);
}

/** Either folder below the user's that is there, else the first; NULL when memory runs out. */
static char *usual_home(const char *user) {
    static const char *const FOLDERS[2] = {CLAUDE_HOME_FOLDER, CLAUDE_OTHER_HOME_FOLDER};
    for (size_t index = 0; index < 2; index++) {
        const char *segments[2] = {user, FOLDERS[index]};
        char *home = spisor_path_join(IS_WINDOWS, segments, 2);
        int is_out_of_memory = 0;
        if (home == NULL || is_folder(home, &is_out_of_memory)) {
            return home;
        }
        spisor_memory_release(home);
        if (is_out_of_memory) {
            return NULL;
        }
    }
    const char *segments[2] = {user, FOLDERS[0]};
    return spisor_path_join(IS_WINDOWS, segments, 2);
}

char *claude_home(const cJSON *environment, cJSON **refusal) {
    *refusal = NULL;
    for (size_t index = 0; index < sizeof VARIABLES / sizeof *VARIABLES; index++) {
        const char *value = environment_filled_value(environment, VARIABLES[index].name);
        if (value != NULL && spisor_path_is_absolute(IS_WINDOWS, value)) {
            return spisor_memory_duplicate_text(value);
        }
        if (value != NULL) {
            *refusal = relative_refusal(&VARIABLES[index], value);
            return NULL;
        }
    }
    const char *user = environment_user_home(environment);
    if (user == NULL) {
        const char *message = "the folder of your user is not known";
        *refusal = cli_refusal(&message, 1, IS_WINDOWS ? "set USERPROFILE to it" : "set HOME to it");
        return NULL;
    }
    return usual_home(user);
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
        environment_variables(spisor_program_environment(program), &argument.environment_count);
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
    return status == SPISOR_NONE || *binary != NULL;
}
