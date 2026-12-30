#include "asking.h"
#include "cli/child.h"
#include "server_sign_in.h"
#include "spisor/allocation.h"

/** @file What Claude Code is handed to sign in to a server whose name a repository wrote. */

static const char *const NAMES[] = {"seeds", "--scope", "-h", "--", "", "a b", " a", "a\\", "a\"b", "a\\\"b", "a%PATH%b", "a!b",
                                    "a&b", "a|b", "a<b", "a^b", "a\nb", "a\r\nb", "a\tb", "a'b"};
#define NAME_COUNT (sizeof NAMES / sizeof *NAMES)

/** Expects id to have reached the stand-in, started as command says, as one word behind `--`. */
static void expect_handed_on(const asking_page *page, const cJSON *command, const char *id) {
    int exit_code = -1;
    cJSON *refusal = NULL;
    CHECK(cli_run_child(json_text(command, "executable"), member(command, "arguments"), page->environment, NULL, NULL,
                        &exit_code, &refusal));
    CHECK(exit_code == 0 && refusal == NULL);
    cJSON_Delete(refusal);
    const char *parts[3] = {"mcp login -- ", id, "\n"};
    char *expected = spisor_joined_text(parts, 3);
    char *calls = read_text(page->folder, "calls");
    check_text_or_none(calls, expected, id);
    spisor_memory_release(calls);
    spisor_memory_release(expected);
    remove_text(page->folder, "calls");
}

static void expect_refused(const asking_page *page, const char *binary, const char *id, const char *said) {
    cJSON *refusal = NULL;
    cJSON *command = server_sign_in(binary, page->environment, id, &refusal);
    CHECK(command == NULL);
    check_text_or_none(json_text(refusal, "message"), said, id);
    CHECK(json_text(refusal, "fix") != NULL);
    cJSON_Delete(command);
    cJSON_Delete(refusal);
}

static void a_name_claude_code_finds_no_server_by_is_refused(void) {
    asking_page page;
    open_page(&page, "sign-in-lost");
    expect_refused(&page, page.place.binary, "__proto__", "Claude Code finds no server by the name __proto__");
    close_page(&page);
}

static void any_name_is_handed_on_by_a_program(void) {
    asking_page page;
    open_page(&page, "sign-in");
    for (size_t index = 0; index < NAME_COUNT; index++) {
        cJSON *refusal = NULL;
        cJSON *command = server_sign_in(page.place.binary, page.environment, NAMES[index], &refusal);
        CHECK(command != NULL && refusal == NULL);
        expect_handed_on(&page, command, NAMES[index]);
        cJSON_Delete(command);
    }
    close_page(&page);
}

#if defined(_WIN32)
#define NPM_SHIM                                                                                                       \
    "@ECHO off\r\nGOTO start\r\n:find_dp0\r\nSET dp0=%~dp0\r\nEXIT /b\r\n:start\r\nSETLOCAL\r\nCALL :find_dp0\r\n"      \
    "\"%dp0%\\node_modules\\claude.exe\"   %*\r\n"

static void npms_batch_file_is_started_as_its_program(void) {
    asking_page page;
    open_page(&page, "sign-in-npm");
    write_text(page.folder, "claude.cmd", NPM_SHIM);
    char *shim = below(page.folder, "claude.cmd");
    char *program = below(page.folder, "node_modules\\claude.exe");
    cJSON *refusal = NULL;
    cJSON *command = server_sign_in(shim, page.environment, "a\"&b", &refusal);
    CHECK(refusal == NULL);
    check_text_or_none(json_text(command, "executable"), program, "the program of npm's batch file");
    expect_json(member(command, "arguments"), "[\"mcp\",\"login\",\"--\",\"a\\\"&b\"]", "what it is handed");
    cJSON_Delete(command);
    spisor_memory_release(program);
    spisor_memory_release(shim);
    close_page(&page);
}

static void another_batch_file_is_handed_no_name_it_may_act_on(void) {
    asking_page page;
    open_page(&page, "sign-in-batch");
    write_text(page.folder, "claude.cmd", "@\"" FAKE_CLAUDE_PATH "\" %*\r\n");
    char *batch = below(page.folder, "claude.cmd");
    static const char *const SAFE[] = {"seeds", "--scope", "a b"};
    for (size_t index = 0; index < sizeof SAFE / sizeof *SAFE; index++) {
        cJSON *refusal = NULL;
        cJSON *command = server_sign_in(batch, page.environment, SAFE[index], &refusal);
        CHECK(refusal == NULL);
        expect_handed_on(&page, command, SAFE[index]);
        cJSON_Delete(command);
    }
#define MAY_ACT " in its name, which Windows may act on instead of handing it to Claude Code"
    expect_refused(&page, batch, "a\"b", "there is a quote" MAY_ACT);
    expect_refused(&page, batch, "a\nb", "there is a line break" MAY_ACT);
    expect_refused(&page, batch, "a&b", "there is an ampersand" MAY_ACT);
    expect_refused(&page, batch, "%PATH%", "there is a percent sign" MAY_ACT);
    char longest[9001];
    memset(longest, 'a', sizeof longest - 1);
    longest[sizeof longest - 1] = '\0';
    expect_refused(&page, batch, longest, "its name is too long for Windows to hand it to Claude Code");
    char *far = below(page.folder, longest);
    char *far_batch = below(far, "claude.cmd");
    expect_refused(&page, far_batch, "seeds", "the path of Claude Code is too long for Windows to start it");
    spisor_memory_release(far_batch);
    spisor_memory_release(far);
    CHECK(!has_file(page.folder, "calls"));
    spisor_memory_release(batch);
    close_page(&page);
}
#endif

int main(void) {
    a_name_claude_code_finds_no_server_by_is_refused();
    any_name_is_handed_on_by_a_program();
#if defined(_WIN32)
    npms_batch_file_is_started_as_its_program();
    another_batch_file_is_handed_no_name_it_may_act_on();
#endif
    return check_summary("server_sign_in_test");
}
