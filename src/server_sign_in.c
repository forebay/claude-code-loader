#include "server_sign_in.h"

#include <string.h>

#include "cli/npm_shim.h"
#include "cli/refusal.h"
#include "cli/windows_command.h"
#include "said.h"
#include "spisor/allocation.h"
#include "system.h"
#include "text.h"
#if defined(_WIN32)
#include "cli/windows_line.h"
#endif

#define LOST_NAME "__proto__"

static cJSON *start_of(const char *binary, const cJSON *words, const cJSON *environment) {
    int is_out_of_memory = 0;
    int may_be_npms = IS_WINDOWS && cli_needs_command_shell(binary);
    cJSON *start = may_be_npms ? cli_npm_shim_start(binary, words, environment, &is_out_of_memory) : NULL;
    if (start != NULL || is_out_of_memory) {
        return start;
    }
    start = cJSON_CreateObject();
    return whole_or_nothing(start, start != NULL && cJSON_AddStringToObject(start, "executable", binary) != NULL &&
                                       add_new_item(start, "arguments", cJSON_Duplicate(words, 1)));
}

#if defined(_WIN32)
static cJSON *long_refusal(int is_paths_fault) {
    const char *said = is_paths_fault ? "the path of Claude Code is too long for Windows to start it"
                                      : "its name is too long for Windows to hand it to Claude Code";
    return cli_refusal(&said, 1, is_paths_fault ? "install Claude Code in a folder with a shorter path"
                                                : "give it a shorter name where it is set up");
}

static cJSON *hazard_refusal(const char *hazard) {
    const char *acted_on[3] = {"there is ", hazard, " in its name, which Windows may act on instead of handing it to Claude Code"};
    return cli_refusal(acted_on, 3, "give it another name where it is set up, or install Claude Code with the vendor's own "
                                    "installer");
}

/** Whether start reaches its program as it stands; 0 with *refusal set when not, or with it NULL when memory runs out. */
static int is_handed_on(const cJSON *start, const char *id, const cJSON *environment, cJSON **refusal) {
    const char *executable = json_text(start, "executable");
    const cJSON *arguments = member(start, "arguments");
    cJSON *refused = NULL;
    wchar_t *line = cli_windows_line(executable, arguments, environment, &refused);
    int position;
    if (refused != NULL) {
        const char *hazard = cli_needs_command_shell(executable) ? cli_batch_hazard(arguments, &position) : NULL;
        *refusal = hazard != NULL ? hazard_refusal(hazard) : long_refusal(strlen(executable) > strlen(id));
    }
    int is_whole = line != NULL;
    cJSON_Delete(refused);
    spisor_memory_release(line);
    return is_whole;
}
#else
static int is_handed_on(const cJSON *start, const char *id, const cJSON *environment, cJSON **refusal) {
    (void)start;
    (void)id;
    (void)environment;
    (void)refusal;
    return 1;
}
#endif

/** @implNote Claude Code 2.1.358 keeps its servers in an object of JavaScript, in which this one name is no member. */
static int is_findable(const char *id) {
    return strcmp(id, LOST_NAME) != 0;
}

cJSON *server_sign_in(const char *binary, const cJSON *environment, const char *id, cJSON **refusal) {
    if (!is_findable(id)) {
        const char *said = "Claude Code finds no server by the name " LOST_NAME;
        *refusal = cli_refusal(&said, 1, "give it another name where it is set up");
        return NULL;
    }
    const char *const words[] = {"mcp", "login", "--", id};
    cJSON *said = cJSON_CreateStringArray(words, sizeof words / sizeof *words);
    cJSON *start = said == NULL ? NULL : start_of(binary, said, environment);
    *refusal = NULL;
    cJSON_Delete(said);
    return whole_or_nothing(start, start != NULL && is_handed_on(start, id, environment, refusal));
}
