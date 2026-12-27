#include "application.h"
#include "asking.h"
#include "claude.h"

/** @file Claude Code missing or too old: the command that is shown, and that only a yes to it runs anything. */

#if defined(_WIN32)
#define INSTALL "irm https://claude.ai/install.ps1 | iex"
#define SHELL "C:\\Windows\\System32\\WindowsPowerShell\\v1.0\\powershell.exe"
#else
#define INSTALL "curl -fsSL https://claude.ai/install.sh | bash"
#define SHELL "/bin/sh"
#endif

static void expect_state(const char *binary, int is_refused, const char *version, const char *state, const char *command) {
    cJSON *environment = cJSON_Parse("{\"SystemRoot\":\"C:\\\\Windows\"}");
    cJSON *said = version == NULL ? NULL : cJSON_Parse(version);
    cJSON *answer = application_state(binary, is_refused, said, environment);
    check_text(json_text(answer, "state"), state, "the state");
    check_text(json_text(answer, "lowest"), CLAUDE_LOWEST_VERSION, "the lowest version");
    check_text_or_none(json_text(answer, "version"), binary == NULL ? NULL : json_text(said, "version"), "the version");
    check_text_or_none(json_text(member(answer, "command"), "text"), command, state);
    cJSON_Delete(answer);
    cJSON_Delete(said);
    cJSON_Delete(environment);
}

static void what_is_wrong_comes_with_the_vendors_command(void) {
    expect_state(NULL, 0, NULL, "missing", INSTALL);
    expect_state("/bin/claude", 0, "{\"version\":\"2.1.99\",\"isSupported\":false}", "too-old", "claude update");
    expect_state("/bin/claude", 0, "{\"version\":\"2.1.358\",\"isSupported\":true}", "usable", NULL);
    expect_state("/bin/claude", 0, NULL, "unknown", NULL);
    expect_state(NULL, 1, NULL, "unknown", NULL);
}

static void the_vendors_command_goes_to_a_shell_whole(void) {
    cJSON *environment = cJSON_Parse("{\"SystemRoot\":\"C:\\\\Windows\"}");
    cJSON *answer = application_state(NULL, 0, NULL, environment);
    const cJSON *command = member(answer, "command");
    check_text(json_text(command, "executable"), SHELL, "the shell");
    check_text(cJSON_GetStringValue(cJSON_GetArrayItem(member(command, "arguments"), 1)), INSTALL, "what it runs");
    CHECK(cJSON_GetArraySize(member(command, "arguments")) == 2);
    cJSON_Delete(answer);
    cJSON_Delete(environment);
}

static void only_what_was_agreed_to_is_run(void) {
    asking_page page;
    cJSON *refusal = NULL;
    int exit_code = -1;
    open_page(&page, "agreed");
    write_text(page.folder, "update.code", "3");
    cJSON *version = cJSON_Parse("{\"version\":\"2.1.99\",\"isSupported\":false}");
    cJSON *answer = application_state(FAKE_CLAUDE_PATH, 0, version, page.environment);
    const cJSON *command = member(answer, "command");
    CHECK(!run_application_command(command, "claude upgrade", page.environment, &exit_code, &refusal));
    CHECK(refusal != NULL && strstr(json_text(refusal, "message"), "nothing was run") != NULL);
    cJSON_Delete(refusal);
    refusal = NULL;
    CHECK(!run_application_command(command, NULL, page.environment, &exit_code, &refusal));
    cJSON_Delete(refusal);
    refusal = NULL;
    CHECK(!has_file(page.folder, "calls"));
    CHECK(run_application_command(command, "claude update", page.environment, &exit_code, &refusal));
    CHECK(refusal == NULL && exit_code == 3);
    char *calls = read_text(page.folder, "calls");
    check_text(calls, "update\n", "what was run");
    spisor_memory_release(calls);
    cJSON_Delete(answer);
    cJSON_Delete(version);
    close_page(&page);
}

int main(void) {
    what_is_wrong_comes_with_the_vendors_command();
    the_vendors_command_goes_to_a_shell_whole();
    only_what_was_agreed_to_is_run();
    return check_summary("application_test");
}
