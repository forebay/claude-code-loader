#include "application.h"

#include <string.h>

#include "claude.h"
#include "cli/child.h"
#include "cli/refusal.h"
#include "program/environment.h"
#include "said.h"
#include "spisor/allocation.h"
#include "spisor/path.h"
#include "system.h"
#include "text.h"

/** A command as the vendor writes it, and the shell it is written for. */
#if defined(_WIN32)
#define INSTALL_COMMAND "irm https://claude.ai/install.ps1 | iex"
#define SHELL_OPTION "-Command"
#define SHELL_BELOW_SYSTEM "System32/WindowsPowerShell/v1.0/powershell.exe"
#define VENDORS_BINARY ".local/bin/claude.exe"
#else
#define INSTALL_COMMAND "curl -fsSL https://claude.ai/install.sh | bash"
#define SHELL_OPTION "-c"
#define SHELL "/bin/sh"
#define VENDORS_BINARY ".local/bin/claude"
#endif

#define UPDATE_WORD "update"
#define UPDATE_COMMAND CLAUDE_BINARY " " UPDATE_WORD

static char *shell_path(const cJSON *environment) {
#if defined(_WIN32)
    const char *system = filled_text(spisor_program_variable(environment, "SystemRoot"));
    const char *segments[2] = {system == NULL ? "C:\\Windows" : system, SHELL_BELOW_SYSTEM};
    return spisor_path_join(IS_WINDOWS, segments, 2);
#else
    (void)environment;
    return spisor_memory_duplicate_text(SHELL);
#endif
}

static cJSON *command_of(const char *text, const char *executable, const char *const *arguments, int count) {
    cJSON *command = cJSON_CreateObject();
    return whole_or_nothing(command, command != NULL && cJSON_AddStringToObject(command, "text", text) != NULL &&
                                         cJSON_AddStringToObject(command, "executable", executable) != NULL &&
                                         add_new_item(command, "arguments", cJSON_CreateStringArray(arguments, count)));
}

static cJSON *install_command(const cJSON *environment) {
    static const char *const ARGUMENTS[2] = {SHELL_OPTION, INSTALL_COMMAND};
    char *shell = shell_path(environment);
    cJSON *command = shell == NULL ? NULL : command_of(INSTALL_COMMAND, shell, ARGUMENTS, 2);
    spisor_memory_release(shell);
    return command;
}

/** @implNote Claude Code updates itself the way it was installed, where the installer would put a second one beside it. */
static cJSON *update_command(const char *binary) {
    static const char *const ARGUMENTS[1] = {UPDATE_WORD};
    return command_of(UPDATE_COMMAND, binary, ARGUMENTS, 1);
}

static const char *state_of(const char *binary, int is_refused, const cJSON *version) {
    if (binary == NULL && !is_refused) {
        return "missing";
    }
    if (binary == NULL || json_text(version, "version") == NULL) {
        return "unknown";
    }
    return cJSON_IsTrue(member(version, "isSupported")) ? "usable" : "too-old";
}

/** The vendor's command for a state that has one, else null. */
static cJSON *command_for(const char *state, const char *binary, const cJSON *environment) {
    return strcmp(state, "missing") == 0   ? install_command(environment)
           : strcmp(state, "too-old") == 0 ? update_command(binary)
                                           : cJSON_CreateNull();
}

cJSON *application_state(const char *binary, int is_refused, const cJSON *version, const cJSON *environment) {
    const char *state = state_of(binary, is_refused, version);
    cJSON *answer = cJSON_CreateObject();
    int is_added = add_new_item(answer, "command", command_for(state, binary, environment));
    return whole_or_nothing(answer, is_added && cJSON_AddStringToObject(answer, "state", state) != NULL &&
                                        add_text_or_null(answer, "version", binary == NULL ? NULL : version, "version") &&
                                        cJSON_AddStringToObject(answer, "lowest", CLAUDE_LOWEST_VERSION) != NULL);
}

int run_application_command(const cJSON *command, const char *agreed, const cJSON *environment, int *exit_code,
                            cJSON **refusal) {
    const char *text = json_text(command, "text");
    const char *executable = json_text(command, "executable");
    if (text == NULL || executable == NULL || agreed == NULL || strcmp(text, agreed) != 0) {
        const char *message = "this is not the command you said yes to, so nothing was run";
        *refusal = cli_refusal(&message, 1, "look at the command again");
        return 0;
    }
    return cli_run_child(executable, member(command, "arguments"), environment, NULL, NULL, exit_code, refusal);
}

char *vendors_binary(const cJSON *environment) {
    const char *segments[2] = {spisor_program_user_home(environment), VENDORS_BINARY};
    return segments[0] == NULL ? NULL : spisor_path_join(IS_WINDOWS, segments, 2);
}
