#include <stdio.h>
#include <string.h>

#include "check.h"
#include "environment/compaction.h"
#include "environment/variables.h"

/**
 * @file
 * What a launch adds to its application's environment for a session: nothing without a provider and a mapped model, and
 * never over a variable the user set.
 */

#define QUIET                                                                                                         \
    "\"DISABLE_FEEDBACK_COMMAND\": \"1\", \"CLAUDE_CODE_DISABLE_FEEDBACK_SURVEY\": \"1\", "                                \
    "\"DISABLE_ERROR_REPORTING\": \"1\""
#define TELEMETRY "\"DISABLE_TELEMETRY\": \"1\""
#define FRONT_DOOR "http://127.0.0.1:9"
#define MAPPED "[\"p:m\"]"

/** A model of the provider p as the front door lists it, its other members to follow. */
#define LISTED(id) "{\"provider\": \"p\", \"id\": \"" id "\""

typedef struct launch_case {
    const char *environment;
    const char *mapped;
    int has_provider;
    const char *settings;
    int has_own_login;
} launch_case;

static void expect_started(launch_case given, const char *expected_json, int expected_warnings, const char *label) {
    cJSON *environment = cJSON_Parse(given.environment);
    cJSON *mapped = cJSON_Parse(given.mapped);
    cJSON *settings = cJSON_Parse(given.settings);
    cJSON *warnings = cJSON_CreateArray();
    cJSON *expected = cJSON_Parse(expected_json);
    session_models models = {mapped, "p:m", 0, NULL, 0, 0, 0, NULL, NULL};
    session_facts facts = {&models, {NULL, NULL}, given.has_provider ? FRONT_DOOR : NULL, given.has_provider, settings,
                           !given.has_own_login};
    CHECK(expected != NULL);
    CHECK(add_session_variables(environment, &facts, warnings));
    if (!cJSON_Compare(environment, expected, 1) || cJSON_GetArraySize(warnings) != expected_warnings) {
        char *started = cJSON_PrintUnformatted(environment);
        char *warned = cJSON_PrintUnformatted(warnings);
        fprintf(stderr, "%s: started with %s, warned %s\n", label, started, warned);
        cJSON_free(warned);
        cJSON_free(started);
        check_failures++;
    }
    cJSON_Delete(expected);
    cJSON_Delete(warnings);
    cJSON_Delete(settings);
    cJSON_Delete(mapped);
    cJSON_Delete(environment);
}

static void a_session_with_no_provider_and_nothing_mapped_keeps_what_the_user_has(void) {
    expect_started((launch_case){"{\"MINE\": \"1\"}", "[]", 0, "{}", 0}, "{\"MINE\": \"1\"}", 0, "bare session");
}

static void a_mapped_model_alone_adds_only_the_tier_claude_code_starts_on(void) {
    expect_started((launch_case){"{}", MAPPED, 0, "{}", 0}, "{\"ANTHROPIC_DEFAULT_MODEL\": \"opus\"}", 0,
                   "mapped with no provider");
}

static void a_provider_switches_off_what_would_reach_nobody(void) {
    expect_started((launch_case){"{}", "[]", 1, "{}", 0}, "{" QUIET ", " TELEMETRY "}", 0, "no login of its own");
    expect_started((launch_case){"{}", "[]", 1, "{}", 1}, "{" QUIET "}", 0, "a login of its own keeps telemetry");
}

static void each_switch_has_a_setting_of_its_own(void) {
    expect_started((launch_case){"{}", "[]", 1, "{\"variables\": {\"DISABLE_FEEDBACK_COMMAND\": false}}", 1},
                   "{\"CLAUDE_CODE_DISABLE_FEEDBACK_SURVEY\": \"1\", \"DISABLE_ERROR_REPORTING\": \"1\"}", 0, "one switched off");
    expect_started((launch_case){"{}", "[]", 1, "{\"variables\": {\"DISABLE_FEEDBACK_COMMAND\": \"false\"}}", 1},
                   "{" QUIET "}", 1, "a setting that is no switch");
    expect_started((launch_case){"{}", "[]", 1, "{\"variables\": {\"DISABLE_TELEMETRY\": true}}", 1},
                   "{" QUIET ", " TELEMETRY "}", 0, "telemetry switched off with a login of its own");
    expect_started((launch_case){"{}", "[]", 1, "{\"variables\": {\"DISABLE_TELEMETRY\": false}}", 0}, "{" QUIET "}", 0,
                   "telemetry kept with no login of its own");
}

static void a_variable_the_user_set_stands_even_when_it_is_empty(void) {
    const char *own = "{\"ANTHROPIC_DEFAULT_MODEL\": \"mine\", \"CLAUDE_CODE_MAX_CONTEXT_TOKENS\": \"200000\", "
                      "\"DISABLE_FEEDBACK_COMMAND\": \"\", \"CLAUDE_CODE_DISABLE_FEEDBACK_SURVEY\": \"\", "
                      "\"DISABLE_ERROR_REPORTING\": \"0\", \"DISABLE_TELEMETRY\": \"\"}";
    expect_started((launch_case){own, MAPPED, 1, "{}", 0}, own, 0, "the user's own values");
}

static void a_front_door_that_lists_nothing_leaves_the_assumed_window(void) {
    expect_started((launch_case){"{}", MAPPED, 1, "{}", 1},
                   "{\"ANTHROPIC_DEFAULT_MODEL\": \"opus\", \"CLAUDE_CODE_MAX_CONTEXT_TOKENS\": \"200000\", " QUIET "}", 1,
                   "no listing");
}

/** What is added when a front door lists the mapped model `m` as `model_json` says, over what the user set in `own`. */
static void expect_limits(const char *model_json, const char *own, const char *expected, const char *warned) {
    char listing_json[256];
    char environment_json[256];
    snprintf(listing_json, sizeof listing_json, "{\"data\": [%s]}", model_json);
    snprintf(environment_json, sizeof environment_json, "{\"ANTHROPIC_DEFAULT_MODEL\": \"\"%s}", own);
    cJSON *listing = cJSON_Parse(listing_json);
    cJSON *known = cJSON_Parse("{\"p:m\": {\"window\": 80000, \"output\": 9000}}");
    cJSON *environment = cJSON_Parse(environment_json);
    cJSON *mapped = cJSON_Parse(MAPPED);
    cJSON *warnings = cJSON_CreateArray();
    session_models models = {mapped, "p:m", 0, NULL, 0, 0, 0, NULL, NULL};
    session_facts facts = {&models, {listing, known}, FRONT_DOOR, 1, NULL, 1};
    char added[128];
    CHECK(add_session_variables(environment, &facts, warnings));
    const char *window = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(environment, "CLAUDE_CODE_MAX_CONTEXT_TOKENS"));
    const char *reply = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(environment, "CLAUDE_CODE_MAX_OUTPUT_TOKENS"));
    const char *warning = cJSON_GetStringValue(cJSON_GetArrayItem(warnings, 0));
    snprintf(added, sizeof added, "%s %s", window == NULL ? "none" : window, reply == NULL ? "none" : reply);
    check_text(added, expected, model_json);
    CHECK(cJSON_GetArraySize(warnings) == (warned == NULL ? 0 : 1));
    CHECK(warned == NULL || (warning != NULL && check_text(warning, warned, model_json)));
    cJSON_Delete(warnings);
    cJSON_Delete(mapped);
    cJSON_Delete(environment);
    cJSON_Delete(known);
    cJSON_Delete(listing);
}

/** The variable for the reply would hold for Claude Code's own model on the user's login too. */
static void the_own_login_is_told_of_no_shorter_reply(void) {
    cJSON *own_login = cJSON_Parse("{\"haiku\": []}");
    cJSON *listing = cJSON_Parse("{\"data\": [" LISTED("m") ", \"max_input_tokens\": 50000, \"max_tokens\": 9000}]}");
    cJSON *mapped = cJSON_Parse(MAPPED);
    cJSON *environment = cJSON_CreateObject();
    cJSON *warnings = cJSON_CreateArray();
    session_models models = {mapped, "p:m", 0, NULL, 0, 0, 0, own_login, NULL};
    session_facts facts = {&models, {listing, NULL}, FRONT_DOOR, 1, NULL, 1};
    CHECK(add_session_variables(environment, &facts, warnings));
    check_text(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(environment, "CLAUDE_CODE_MAX_CONTEXT_TOKENS")), "50000", "the window");
    CHECK(cJSON_GetObjectItemCaseSensitive(environment, "CLAUDE_CODE_MAX_OUTPUT_TOKENS") == NULL);
    cJSON_Delete(warnings);
    cJSON_Delete(environment);
    cJSON_Delete(mapped);
    cJSON_Delete(listing);
    cJSON_Delete(own_login);
}

static void a_small_window_leaves_room_by_a_shorter_reply(void) {
    expect_limits(LISTED("m") ", \"max_input_tokens\": 64000}", "", "64000 16000", NULL);
    expect_limits(LISTED("m") ", \"max_input_tokens\": 64000, \"max_tokens\": 8192}", "", "64000 8192", NULL);
    expect_limits(LISTED("m") ", \"max_input_tokens\": 64000, \"max_tokens\": 60000}", "", "64000 16000", NULL);
    expect_limits(LISTED("m") ", \"max_input_tokens\": 99999}", "", "99999 24999", NULL);
    expect_limits(LISTED("m") ", \"max_input_tokens\": 100000, \"max_tokens\": 8192}", "", "100000 none", NULL);
}

static void a_window_nobody_states_is_assumed_and_the_reply_follows_it(void) {
    const char *warning = "the provider of p:m does not say how large its context is, so 200000 tokens are "
                          "assumed: state the real size in the settings of the provider that offers it, or set CLAUDE_CODE_MAX_CONTEXT_TOKENS";
    expect_limits(LISTED("m") "}", "", "200000 none", warning);
    expect_limits(LISTED("m") ", \"max_input_tokens\": 0, \"max_tokens\": 0}", "", "200000 none", warning);
    expect_limits(LISTED("m") "}", ", \"CLAUDE_CODE_MAX_CONTEXT_TOKENS\": \"32000\"", "32000 8000", NULL);
}

static void the_users_own_limits_stand_and_their_window_still_shortens_the_reply(void) {
    const char *large = LISTED("m") ", \"max_input_tokens\": 200000}";
    expect_limits(LISTED("m") ", \"max_input_tokens\": 64000}", ", \"CLAUDE_CODE_MAX_OUTPUT_TOKENS\": \"5\"", "64000 5", NULL);
    expect_limits(large, ", \"CLAUDE_CODE_MAX_CONTEXT_TOKENS\": \"32000\"", "32000 8000", NULL);
    expect_limits(large, ", \"CLAUDE_CODE_MAX_CONTEXT_TOKENS\": \"64k\"", "64k 16000", NULL);
    expect_limits(large, ", \"CLAUDE_CODE_MAX_CONTEXT_TOKENS\": \"64K\"", "64K 16000", NULL);
    expect_limits(large, ", \"CLAUDE_CODE_MAX_CONTEXT_TOKENS\": \"1m\"", "1m none", NULL);
    expect_limits(large, ", \"CLAUDE_CODE_MAX_CONTEXT_TOKENS\": \"64kb\"", "64kb none", NULL);
    expect_limits(large, ", \"CLAUDE_CODE_MAX_CONTEXT_TOKENS\": \"k\"", "k none", NULL);
}

static void a_model_too_small_to_use_is_named(void) {
    expect_limits(LISTED("m") ", \"max_input_tokens\": 32000}", "", "32000 8000",
                  "p:m has a context of 32000 tokens, too small for Claude Code, which will drop most of the conversation at "
                  "nearly every turn");
    expect_limits(LISTED("m") ", \"max_input_tokens\": 45000}", "", "45000 11250", NULL);
}

/** A slow provider's model keeps the size it had, and says that rather than that nobody states one. */
static void a_model_not_listed_yet_counts_as_at_an_earlier_start(void) {
    expect_limits("", "", "80000 9000",
                  "no provider has listed p:m so far, so its context counts as the 80000 tokens it had at an "
                  "earlier start");
}

/** What is said where nobody mapped anything and the models `ids` answer the tiers, Claude Code's own too with has_own. */
static void expect_unmapped(const char *ids, int has_own, const char *expected, const char *const *warned, size_t count) {
    char added[128];
    cJSON *listing = cJSON_Parse("{\"data\": [" LISTED("large") ", \"max_input_tokens\": 1000000}, "
                                 LISTED("twin") ", \"max_input_tokens\": 1000000}, "
                                 LISTED("middle") ", \"max_input_tokens\": 200000}, "
                                 LISTED("little") ", \"max_input_tokens\": 32000, \"max_tokens\": 2048}]}");
    cJSON *environment = cJSON_CreateObject();
    cJSON *warnings = cJSON_CreateArray();
    session_models models = {cJSON_Parse(ids), NULL, has_own, NULL, 0, 0, 0, NULL, NULL};
    session_facts facts = {&models, {listing, NULL}, FRONT_DOOR, 1, NULL, 1};
    CHECK(add_session_variables(environment, &facts, warnings));
    const char *reply = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(environment, "CLAUDE_CODE_MAX_OUTPUT_TOKENS"));
    snprintf(added, sizeof added, "%s %s", cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(environment, "CLAUDE_CODE_MAX_CONTEXT_TOKENS")),
             reply == NULL ? "none" : reply);
    check_text(added, expected, ids);
    CHECK(cJSON_GetArraySize(warnings) == (int)count);
    for (size_t index = 0; index < count; index++) {
        check_text(cJSON_GetStringValue(cJSON_GetArrayItem(warnings, (int)index)), warned[index], ids);
    }
    cJSON_Delete(models.ids);
    cJSON_Delete(warnings);
    cJSON_Delete(environment);
    cJSON_Delete(listing);
}

/** With one size there is nothing to choose between, so nothing is said. */
static void a_model_nobody_mapped_that_shrinks_the_session_is_named_with_where_to_choose(void) {
    const char *warned[2] = {"p:little has a context of 32000 tokens, too small for Claude Code, which will drop most of the "
                             "conversation at nearly every turn",
                             "p:little sets the limits of this whole session, a context of 32000 tokens and shorter replies, "
                             "though nobody mapped it, because nothing is mapped and it is the smallest model that answers: to choose, map a tier in the setting "
                             "routing.modelMap of claude-code-proxy"};
    expect_unmapped("[\"p:large\", \"p:little\"]", 0, "32000 2048", warned, 2);
    expect_unmapped("[\"p:little\"]", 1, "32000 2048", warned, 2);
    expect_unmapped("[\"p:little\"]", 0, "32000 2048", warned, 1);
    expect_unmapped("[\"p:large\", \"p:twin\"]", 0, "1000000 none", NULL, 0);
    expect_unmapped("[\"p:large\"]", 1, "1000000 none", NULL, 0);
    const char *context[1] = {"p:middle sets the limits of this whole session, a context of 200000 tokens, though nobody mapped "
                              "it, because nothing is mapped and it is the smallest model that answers: to choose, map a tier "
                              "in the setting routing.modelMap of claude-code-proxy"};
    expect_unmapped("[\"p:large\", \"p:middle\"]", 0, "200000 none", context, 1);
}

/** Limits where nothing is mapped and `late` may still join; assumes for nothing known of what it offers. */
static void expect_open(const char *ids, int assumes, const char *expected) {
    char added[128];
    cJSON *listing = cJSON_Parse("{\"data\": [" LISTED("large") ", \"max_input_tokens\": 1000000}, "
                                 LISTED("little") ", \"max_input_tokens\": 50000}]}");
    cJSON *environment = cJSON_CreateObject();
    cJSON *warnings = cJSON_CreateArray();
    session_models models = {cJSON_Parse(ids), NULL, 0, "late", 1, 0, assumes, NULL, NULL};
    session_facts facts = {&models, {listing, NULL}, FRONT_DOOR, 1, NULL, 1};
    CHECK(add_session_variables(environment, &facts, warnings));
    const char *start = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(environment, "ANTHROPIC_DEFAULT_MODEL"));
    const char *window = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(environment, "CLAUDE_CODE_MAX_CONTEXT_TOKENS"));
    snprintf(added, sizeof added, "%s %s", start == NULL ? "none" : start, window == NULL ? "none" : window);
    check_text(added, expected, ids);
    CHECK(cJSON_GetArraySize(warnings) == 0);
    cJSON_Delete(models.ids);
    cJSON_Delete(warnings);
    cJSON_Delete(environment);
    cJSON_Delete(listing);
}

static void what_a_late_provider_offers_counts_with_the_assumed_window_until_it_is_known(void) {
    expect_open("[]", 1, "opus 200000");
    expect_open("[\"p:large\"]", 1, "opus 200000");
    expect_open("[\"p:little\"]", 1, "opus 50000");
    expect_open("[\"p:large\"]", 0, "opus 1000000");
}

#define TOLD(id, tokens)                                                                                              \
    "Claude Code shortens a conversation on your own login once it holds about " tokens " tokens, so that " id " can take "  \
    "over from it: for longer ones put a model with a larger context there, or set CLAUDE_CODE_AUTO_COMPACT_WINDOW yourself"

/**
 * Expects the window and the percentage Claude Code is to shorten its conversations at, and what the user reads, with
 * the models of `own_login`, {slot: ids}, beside the own login; the front door lists every one of them.
 */
static void expect_shortened(const char *own_login_json, const char *environment_json, const char *expected, const char *warned) {
    cJSON *own_login = cJSON_Parse(own_login_json);
    cJSON *environment = cJSON_Parse(environment_json);
    cJSON *mapped = cJSON_Parse("[\"p:tiny\", \"p:small\", \"p:brief\", \"p:even\", \"p:huge\"]");
    cJSON *listing = cJSON_Parse("{\"data\": [" LISTED("tiny") ", \"max_input_tokens\": 8000}, " LISTED("small") ", \"max_input_tokens\": 65536}, "
                                 LISTED("brief") ", \"max_input_tokens\": 131072, \"max_tokens\": 8192}, "
                                 LISTED("even") ", \"max_input_tokens\": 200000}, "
                                 LISTED("huge") ", \"max_input_tokens\": 1000000}]}");
    cJSON *warnings = cJSON_CreateArray();
    session_models models = {mapped, "p:even", 0, NULL, 0, 0, 0, own_login, NULL};
    session_facts facts = {&models, {listing, NULL}, FRONT_DOOR, 1, NULL, 0};
    char added[128];
    CHECK(listing != NULL && add_compaction(environment, &facts, warnings));
    const char *window = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(environment, "CLAUDE_CODE_AUTO_COMPACT_WINDOW"));
    const char *percent = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(environment, "CLAUDE_AUTOCOMPACT_PCT_OVERRIDE"));
    const char *warning = cJSON_GetStringValue(cJSON_GetArrayItem(warnings, 0));
    snprintf(added, sizeof added, "%s %s", window == NULL ? "none" : window, percent == NULL ? "none" : percent);
    check_text(added, expected, own_login_json);
    check_text(warning == NULL ? "nothing" : warning, warned, own_login_json);
    cJSON_Delete(warnings);
    cJSON_Delete(listing);
    cJSON_Delete(mapped);
    cJSON_Delete(environment);
    cJSON_Delete(own_login);
}

static void a_conversation_on_the_own_login_stays_short_enough_for_who_takes_over(void) {
    expect_shortened("{\"opus\": [\"p:even\"]}", "{}", "170000 none", TOLD("p:even", "137000"));
    expect_shortened("{\"opus\": [\"p:brief\"]}", "{}", "142880 none", TOLD("p:brief", "109000"));
    expect_shortened("{\"opus\": [\"p:small\"]}", "{}", "100000 45", TOLD("p:small", "36000"));
    expect_shortened("{\"opus\": [\"p:huge\", \"p:even\"], \"sonnet\": [\"p:brief\"]}", "{}", "142880 none", TOLD("p:brief", "109000"));
    expect_shortened("{\"opus\": [\"p:tiny\"]}", "{}", "100000 1", TOLD("p:tiny", "1"));
}

static void nothing_shortens_a_conversation_that_needs_it_not(void) {
    expect_shortened("{}", "{}", "none none", "nothing");
    expect_shortened("{\"opus\": []}", "{}", "none none", "nothing");
    expect_shortened("{\"opus\": [\"p:huge\"]}", "{}", "none none", "nothing");
    expect_shortened("{\"opus\": [\"p:small\"]}", "{\"CLAUDE_CODE_AUTO_COMPACT_WINDOW\": \"900000\"}", "900000 none", "nothing");
    expect_shortened("{\"opus\": [\"p:small\"]}", "{\"CLAUDE_AUTOCOMPACT_PCT_OVERRIDE\": \"30\"}", "100000 30", TOLD("p:small", "24000"));
    expect_shortened("{\"opus\": [\"p:small\"]}", "{\"CLAUDE_AUTOCOMPACT_PCT_OVERRIDE\": \"70\"}", "100000 70",
                     "a conversation on your own login can outgrow p:small, which then cannot take over from it, as you set "
                     "CLAUDE_AUTOCOMPACT_PCT_OVERRIDE: set it to 45 or less, or put a model with a larger context there");
    expect_shortened("{\"opus\": [\"p:even\"]}", "{\"CLAUDE_AUTOCOMPACT_PCT_OVERRIDE\": \"50\"}", "170000 50", TOLD("p:even", "75000"));
}

int main(void) {
    the_own_login_is_told_of_no_shorter_reply();
    a_conversation_on_the_own_login_stays_short_enough_for_who_takes_over();
    nothing_shortens_a_conversation_that_needs_it_not();
    what_a_late_provider_offers_counts_with_the_assumed_window_until_it_is_known();
    a_model_nobody_mapped_that_shrinks_the_session_is_named_with_where_to_choose();
    a_model_not_listed_yet_counts_as_at_an_earlier_start();
    a_window_nobody_states_is_assumed_and_the_reply_follows_it();
    a_small_window_leaves_room_by_a_shorter_reply();
    the_users_own_limits_stand_and_their_window_still_shortens_the_reply();
    a_model_too_small_to_use_is_named();
    a_session_with_no_provider_and_nothing_mapped_keeps_what_the_user_has();
    a_mapped_model_alone_adds_only_the_tier_claude_code_starts_on();
    a_provider_switches_off_what_would_reach_nobody();
    each_switch_has_a_setting_of_its_own();
    a_variable_the_user_set_stands_even_when_it_is_empty();
    a_front_door_that_lists_nothing_leaves_the_assumed_window();
    return check_summary("variables_test");
}
