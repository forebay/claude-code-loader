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

static void sessions_that_take_no_settings_are_refused(void) {
    expect((const char *const[MOST_ARGUMENTS]){"self-hosted-runner", "--help"},
           "self-hosted-runner runs sessions that take no settings from cc and so go past claude-code-proxy, so nothing was started",
           "start it with `claude self-hosted-runner`");
    expect((const char *const[MOST_ARGUMENTS]){"-p", "self-hosted-runner"}, NULL, NULL);
}

static void a_word_counts_first_and_as_it_is_spelled(void) {
    static const struct {
        const char *arguments[MOST_ARGUMENTS];
        claude_word_kind place;
    } CASES[] = {{{"logs", "x"}, CLAUDE_WORD_WITHOUT_SETTINGS},     {{"stop", "x"}, CLAUDE_WORD_WITHOUT_SETTINGS},
                 {{"attach", "x"}, CLAUDE_WORD_WITHOUT_SETTINGS},   {{"respawn", "x"}, CLAUDE_WORD_WITHOUT_SETTINGS},
                 {{"rc"}, CLAUDE_WORD_BEFORE_SETTINGS},             {{"agents"}, CLAUDE_WORD_BEHIND_SETTINGS},
                 {{"--verbose", "logs"}, CLAUDE_WORD_BEHIND_SETTINGS}, {{"Logs"}, CLAUDE_WORD_BEHIND_SETTINGS},
                 {{"logs of today"}, CLAUDE_WORD_BEHIND_SETTINGS},  {{NULL}, CLAUDE_WORD_BEHIND_SETTINGS}};
    for (size_t index = 0; index < sizeof CASES / sizeof *CASES; index++) {
        CHECK(settings_place(CASES[index].arguments, count_arguments(CASES[index].arguments)) == CASES[index].place);
    }
}

int main(void) {
    a_session_for_the_background_is_refused();
    sessions_that_take_no_settings_are_refused();
    a_word_counts_first_and_as_it_is_spelled();
    return check_summary("unheld_start_test");
}
