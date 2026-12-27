#include "check.h"
#include "environment/settings_arguments.h"
#include "environment/unheld_start.h"
#include "text.h"

/** @file What cannot ask the front door as long as it runs is refused by what was typed, before anything starts. */

#define MOST_ARGUMENTS 4

static size_t count_arguments(const char *const *arguments) {
    size_t count = 0;
    while (count < MOST_ARGUMENTS && arguments[count] != NULL) {
        count++;
    }
    return count;
}

/** Expects arguments to be refused with message and fix, or to start for NULL. */
static void expect(const char *const arguments[MOST_ARGUMENTS], const char *message, const char *fix) {
    cJSON *refusal = NULL;
    int is_held = is_start_held(arguments, count_arguments(arguments), &refusal);
    CHECK(is_held == (refusal == NULL));
    check_text(is_held ? "held" : json_text(refusal, "message"), message == NULL ? "held" : message, arguments[0]);
    check_text(is_held ? "held" : json_text(refusal, "fix"), fix == NULL ? "held" : fix, arguments[0]);
    cJSON_Delete(refusal);
}

#define ENDS                                                                                                          \
    " has the session go on when cc has ended, and claude-code-proxy, which it would ask for its models, ends with cc, " \
    "so nothing was started"

static void a_session_for_the_background_is_refused(void) {
    expect((const char *const[MOST_ARGUMENTS]){"--bg", "hi"}, "--bg" ENDS, "leave --bg out, or start Claude Code with `claude --bg`");
    expect((const char *const[MOST_ARGUMENTS]){"--model", "x", "--background"}, "--background" ENDS,
           "leave --background out, or start Claude Code with `claude --background`");
    expect((const char *const[MOST_ARGUMENTS]){"--name", "--bg"}, NULL, NULL);
    expect((const char *const[MOST_ARGUMENTS]){"-p", "--", "--bg"}, NULL, NULL);
    expect((const char *const[MOST_ARGUMENTS]){"daemon", "run", "--bg"}, NULL, NULL);
    expect((const char *const[MOST_ARGUMENTS]){NULL}, NULL, NULL);
}

#define AT_ANTHROPIC "This runs at Anthropic with your own Claude sign-in, not through forebay."
#define ON_A_RUNNER "This runs on a self-hosted runner of your organization with your own Claude sign-in, not through forebay."
#define IN_THE_APP "This opens the Claude Desktop app, which works with its own sign-in, not through forebay."
#define FOR_OTHERS "This runs cloud sessions of your organization on this computer, not through forebay."

typedef struct start_case {
    const char *arguments[MOST_ARGUMENTS];
    /** What is told of it, NULL for nothing. */
    const char *told;
    int is_left;
} start_case;

static void expect_cases(const start_case *cases, size_t count) {
    for (size_t index = 0; index < count; index++) {
        const char *const *arguments = cases[index].arguments;
        const char *told = told_elsewhere(arguments, count_arguments(arguments));
        check_text(told == NULL ? "nothing" : told, cases[index].told == NULL ? "nothing" : cases[index].told, arguments[0]);
        check_text(is_left_to_claude(arguments, count_arguments(arguments)) ? "left" : "held", cases[index].is_left ? "left" : "held",
                   arguments[0]);
    }
}

static void work_done_elsewhere_is_told_and_left_to_claude_code(void) {
    static const start_case CASES[] = {{{"--cloud", "hi"}, AT_ANTHROPIC, 1},
                                       {{"-p", "--cloud=hi"}, AT_ANTHROPIC, 1},
                                       {{"--model", "x", "--remote", "hi"}, AT_ANTHROPIC, 1},
                                       {{"ultrareview", "12"}, AT_ANTHROPIC, 1},
                                       {{"-p", "hi", "--environment", "ccpool_1"}, ON_A_RUNNER, 1},
                                       {{"--desktop"}, IN_THE_APP, 1},
                                       {{"self-hosted-runner", "--help"}, FOR_OTHERS, 1},
                                       {{"--name", "--cloud"}, NULL, 0},
                                       {{"-p", "--", "--cloud"}, NULL, 0},
                                       {{"--of-tomorrow", "--cloud"}, NULL, 0},
                                       {{"-p", "ultrareview"}, NULL, 0},
                                       {{"--remote-control"}, NULL, 0},
                                       {{"remote-control", "--cloud"}, NULL, 0},
                                       {{"--teleport"}, NULL, 0}};
    expect_cases(CASES, sizeof CASES / sizeof *CASES);
}

/** A word counts first alone, spelled so, and one that can send a prompt goes through the front door. */
static void words_that_send_no_prompt_are_left_to_claude_code(void) {
    static const start_case CASES[] = {{{"logs", "x"}, NULL, 1},
                                       {{"stop", "x"}, NULL, 1},
                                       {{"auth", "logout"}, NULL, 1},
                                       {{"attach", "x"}, NULL, 1},
                                       {{"respawn", "x"}, NULL, 1},
                                       {{"mcp", "list"}, NULL, 1},
                                       {{"plugin", "install", "x"}, NULL, 1},
                                       {{"plugins", "list"}, NULL, 1},
                                       {{"auto-mode", "defaults"}, NULL, 1},
                                       {{"mcp", "serve"}, NULL, 0},
                                       {{"plugin", "eval"}, NULL, 0},
                                       {{"plugin", "of-tomorrow"}, NULL, 0},
                                       {{"auto-mode", "critique"}, NULL, 0},
                                       {{"mcp"}, NULL, 0},
                                       {{"rc"}, NULL, 0},
                                       {{"agents"}, NULL, 0},
                                       {{"--verbose", "logs"}, NULL, 0},
                                       {{"Logs"}, NULL, 0},
                                       {{"logs of today"}, NULL, 0},
                                       {{NULL}, NULL, 0}};
    expect_cases(CASES, sizeof CASES / sizeof *CASES);
}

int main(void) {
    a_session_for_the_background_is_refused();
    work_done_elsewhere_is_told_and_left_to_claude_code();
    words_that_send_no_prompt_are_left_to_claude_code();
    return check_summary("unheld_start_test");
}
