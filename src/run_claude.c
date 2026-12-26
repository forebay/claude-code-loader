#include "run_claude.h"

#include "cli/npm_shim.h"
#include "cli/windows_command.h"
#include "system.h"
#include "text.h"

int run_claude(const char *binary, const cJSON *arguments, const cJSON *environment, const cli_child_watch *watch,
               int *exit_code, cJSON **refusal) {
    int is_out_of_memory = 0;
    int may_be_shim = IS_WINDOWS && cli_needs_command_shell(binary);
    cJSON *behind = may_be_shim ? cli_npm_shim_start(binary, arguments, environment, &is_out_of_memory) : NULL;
    const char *program = behind == NULL ? binary : json_text(behind, "executable");
    const cJSON *handed = behind == NULL ? arguments : member(behind, "arguments");
    *refusal = NULL;
    int has_run = !is_out_of_memory && cli_run_child(program, handed, environment, NULL, watch, exit_code, refusal);
    cJSON_Delete(behind);
    return has_run;
}
