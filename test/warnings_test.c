#include "check.h"
#include "environment/warnings.h"

/**
 * @file
 * A window whose session lacks a provider the user enabled says where its prompts go or why they are refused.
 */

#define STANDARD "{\"application\": {\"label\": \"Acme\"}}"

static void expect_told(session_providers providers, int is_mapped, const char *expected, const char *label) {
    cJSON *standard = cJSON_Parse(STANDARD);
    cJSON *warnings = cJSON_Parse("[\"another\"]");
    CHECK(warn_of_vendor(standard, "acme-loader", &providers, is_mapped, warnings));
    const char *told = cJSON_GetArraySize(warnings) == 1 ? "nothing" : cJSON_GetStringValue(cJSON_GetArrayItem(warnings, 0));
    check_text(told, expected, label);
    cJSON_Delete(warnings);
    cJSON_Delete(standard);
}

static void a_window_says_where_its_prompts_go(void) {
    const char *installed_since = "ghost was installed only after this session began, so a prompt no other provider answers is "
                                  "refused: close every window of acme-loader and start again";
    expect_told((session_providers){0}, 0, "nothing", "no provider enabled");
    expect_told((session_providers){.enabled_since = "far, near"}, 0,
                "what you send goes to Acme's own service and not to far, near, enabled only after this session began: to change "
                "that, close every window of acme-loader and start again",
                "two enabled since");
    expect_told((session_providers){.enabled_since = "far"}, 1, "nothing", "a model is mapped, so nothing goes there");
    expect_told((session_providers){.is_any_planned = 1, .enabled_since = "far"}, 0, "nothing", "the session has a provider");
    expect_told((session_providers){.not_installed = "ghost"}, 1,
                "ghost is enabled and not installed, so a prompt no other provider answers is refused: install it or disable "
                "it, then close every window of acme-loader and start again",
                "one that is not installed");
    expect_told((session_providers){.not_installed = "one, two"}, 0,
                "one, two are enabled and not installed, so a prompt no other provider answers is refused: install them or "
                "disable them, then close every window of acme-loader and start again",
                "two that are not installed");
    expect_told((session_providers){.installed_since = "ghost"}, 0, installed_since, "one that was installed since");
    expect_told((session_providers){.installed_since = "ghost", .enabled_since = "far"}, 0, installed_since,
                "the same with another enabled since, whose prompts do not go to the application's own service");
}

static void expect_own_login_told(const char *slots, const char *expected, const char *label) {
    cJSON *standard = cJSON_Parse(STANDARD);
    cJSON *own_login = cJSON_Parse(slots);
    cJSON *warnings = cJSON_CreateArray();
    CHECK(warn_of_missing_login(standard, own_login, warnings));
    const char *told = cJSON_GetStringValue(cJSON_GetArrayItem(warnings, 0));
    check_text(told == NULL ? "nothing" : told, expected, label);
    cJSON_Delete(warnings);
    cJSON_Delete(own_login);
    cJSON_Delete(standard);
}

static void a_window_says_that_the_login_a_model_is_set_to_is_missing(void) {
    expect_own_login_told("{\"opus\": true}",
                          "opus is set to your own login, but Acme has none: sign in to Acme itself, then start it again", "one");
    expect_own_login_told("{\"opus\": true, \"default\": true}",
                          "opus, default are set to your own login, but Acme has none: sign in to Acme itself, then start it again",
                          "two");
    expect_own_login_told("{}", "nothing", "no model set to it");
}

int main(void) {
    a_window_says_that_the_login_a_model_is_set_to_is_missing();
    a_window_says_where_its_prompts_go();
    return check_summary("warnings_test");
}
