#include "check.h"
#include "environment/warnings.h"

/**
 * @file
 * A window whose session lacks a provider the user enabled says why its prompts are refused.
 */

static void expect_told(session_providers providers, const char *expected, const char *label) {
    cJSON *warnings = cJSON_Parse("[\"another\"]");
    CHECK(warn_of_vendor("acme-loader", &providers, warnings));
    const char *told = cJSON_GetArraySize(warnings) == 1 ? "nothing" : cJSON_GetStringValue(cJSON_GetArrayItem(warnings, 0));
    check_text(told, expected, label);
    cJSON_Delete(warnings);
}

static void a_window_says_why_its_prompts_are_refused(void) {
    expect_told((session_providers){0}, "nothing", "no provider missing");
    expect_told((session_providers){.not_installed = "ghost"},
                "ghost is enabled and not installed, so a prompt no other provider answers is refused: install it or disable "
                "it, then close every window of acme-loader and start again",
                "one that is not installed");
    expect_told((session_providers){.not_installed = "one, two"},
                "one, two are enabled and not installed, so a prompt no other provider answers is refused: install them or "
                "disable them, then close every window of acme-loader and start again",
                "two that are not installed");
    expect_told((session_providers){.installed_since = "ghost"},
                "ghost was installed only after this session began, so a prompt no other provider answers is refused: close "
                "every window of acme-loader and start again",
                "one that was installed since");
}

static void expect_own_login_told(const char *slots, int is_bare, const char *expected, const char *label) {
    cJSON *own_login = cJSON_Parse(slots);
    cJSON *warnings = cJSON_CreateArray();
    CHECK(warn_of_missing_login(own_login, is_bare, warnings));
    const char *told = cJSON_GetStringValue(cJSON_GetArrayItem(warnings, 0));
    check_text(told == NULL ? "nothing" : told, expected, label);
    cJSON_Delete(warnings);
    cJSON_Delete(own_login);
}

static void a_window_says_that_the_login_a_model_is_set_to_is_missing(void) {
    expect_own_login_told("{\"opus\": true}", 0,
                          "opus is set to your own login, but Claude Code has none: sign in to Claude Code itself, then start it again", "one");
    expect_own_login_told("{\"opus\": true, \"default\": true}", 0,
                          "opus, default are set to your own login, but Claude Code has none: sign in to Claude Code itself, then start it again",
                          "two");
    expect_own_login_told("{\"opus\": true}", 1,
                          "opus is set to your own login, but Claude Code goes by no account in bare mode: start it without --bare and "
                          "CLAUDE_CODE_SIMPLE, or set ANTHROPIC_API_KEY", "bare mode");
    expect_own_login_told("{}", 0, "nothing", "no model set to it");
}

int main(void) {
    a_window_says_that_the_login_a_model_is_set_to_is_missing();
    a_window_says_why_its_prompts_are_refused();
    return check_summary("warnings_test");
}
