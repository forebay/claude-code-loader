#include <stdio.h>
#include <string.h>

#include "check.h"
#include "environment/environment.h"
#include "json_of.h"
#include "program/environment.h"
#include "spisor/file.h"
#include "system.h"
#include "text.h"

/** @file What tells the front door the address a launch let the user's own login through for. */

#define ROOT SCRATCH_PATH "/own-header"
#define DOOR "http://127.0.0.1:40001"
#define HEADERS "ANTHROPIC_CUSTOM_HEADERS"
#define OURS "x-claude-code-proxy-upstream: https://models.example/v1"
#define LOGIN "\"ANTHROPIC_API_KEY\": \"of-the-user\""
#define DROPPED " sets " HEADERS ", which drops the header claude-code-proxy needs to send your own login on"

/** What Claude Code is started with, freed; NULL with *refusal set when nothing is started. */
static cJSON *start(const char *variables, const char *upstream, const char *settings, cJSON **refusal) {
    const char *arguments[] = {"--settings", settings};
    claude_models models;
    cJSON *users = json_of(variables, strlen(variables));
    cJSON_AddStringToObject(users, IS_WINDOWS ? "USERPROFILE" : "HOME", ROOT "/user");
    claude_session session = {.environment = users,
                              .folder = ROOT "/project",
                              .arguments = arguments,
                              .argument_count = settings == NULL ? 0 : 2,
                              .managed = {ROOT "/managed", {NULL, NULL}, {NULL, NULL}},
                              .loader_id = "claude-code-loader",
                              .door = {DOOR, "Bearer sk-placeholder"},
                              .address = DOOR,
                              .upstream = upstream,
                              .cache = ROOT "/cache"};
    cJSON *started = claude_environment(&session, &models, refusal);
    CHECK((started == NULL) == (*refusal != NULL));
    claude_models_end(&models);
    cJSON_Delete(users);
    return started;
}

static void expect_headers(const char *variables, const char *upstream, const char *expected) {
    cJSON *refusal = NULL;
    cJSON *started = start(variables, upstream, NULL, &refusal);
    const char *found = spisor_program_variable(started, HEADERS);
    check_text(found == NULL ? "none" : found, expected, variables);
    cJSON_Delete(refusal);
    cJSON_Delete(started);
}

static void the_address_goes_beside_the_users_headers(void) {
    static const char *const UPSTREAM = "https://models.example/v1";
    expect_headers("{}", UPSTREAM, OURS);
    expect_headers("{" LOGIN "}", UPSTREAM, OURS);
    expect_headers("{\"ANTHROPIC_BASE_URL\": \"https://models.example/v1\", " LOGIN "}", UPSTREAM, OURS);
    expect_headers("{\"" HEADERS "\": \"\"}", UPSTREAM, OURS);
    expect_headers("{\"" HEADERS "\": \"X-Team: a\\nX-Other: b\"}", UPSTREAM, "X-Team: a\nX-Other: b\n" OURS);
    expect_headers("{\"" HEADERS "\": \"X-Team: a\\n\"}", UPSTREAM, "X-Team: a\n" OURS);
    expect_headers("{\"" HEADERS "\": \"x-claude-code-proxy-upstream-too: a\"}", UPSTREAM, "x-claude-code-proxy-upstream-too: a\n" OURS);
    expect_headers("{\"" HEADERS "\": \"X-Team: a\"}", NULL, "X-Team: a");
}

static void an_outer_launchs_address_is_replaced(void) {
    static const char *const UPSTREAM = "https://models.example/v1";
    expect_headers("{\"" HEADERS "\": \"X-Team: a\\nx-claude-code-proxy-upstream: https://old.example\"}", UPSTREAM, "X-Team: a\n" OURS);
    expect_headers("{\"" HEADERS "\": \" X-Claude-Code-Proxy-Upstream : https://old.example\\r\\nX-Team: a\"}", UPSTREAM,
                   "X-Team: a\n" OURS);
}

static void what_a_header_cannot_carry_is_escaped(void) {
    expect_headers("{}", "https://models.example/a b/\xC3\xA9\nX-Team: b", "x-claude-code-proxy-upstream: https://models.example/a%20b/%C3%A9%0AX-Team:%20b");
    expect_headers("{}", "https://models.example/%20", "x-claude-code-proxy-upstream: https://models.example/%20");
}

static void expect(const char *variables, const char *settings, const char *message, const char *fix) {
    cJSON *refusal = NULL;
    cJSON *started = start(variables, "https://models.example/v1", settings, &refusal);
    check_text(refusal == NULL ? "started" : json_text(refusal, "message"), message, variables);
    check_text(refusal == NULL ? "started" : json_text(refusal, "fix"), fix, variables);
    cJSON_Delete(refusal);
    cJSON_Delete(started);
}

/** Expects the headers when settings set some, which this program's own settings then hold with ours behind them. */
static void expect_settled(const char *variables, const char *settings, const char *expected) {
    cJSON *refusal = NULL;
    cJSON *started = start(variables, "https://models.example/v1", settings, &refusal);
    const char *found = spisor_program_variable(started, HEADERS);
    check_text(found == NULL ? "none" : found, expected, settings);
    cJSON_Delete(refusal);
    cJSON_Delete(started);
}

static void the_headers_of_the_settings_are_kept_unless_an_organization_drops_ours(void) {
    expect_settled("{" LOGIN "}", "{\"env\": {\"" HEADERS "\": \"X-Team: a\"}}", "X-Team: a\n" OURS);
    expect_settled("{" LOGIN ", \"" HEADERS "\": \"X-Team: b\"}", "{\"env\": {\"" HEADERS "\": \"\"}}", OURS);
    expect_settled("{}", "{\"env\": {\"" HEADERS "\": \"X-Team: a\"}}", "X-Team: a\n" OURS);
    CHECK(spisor_make_directories(ROOT "/managed") == SPISOR_OK);
    static const char MANAGED[] = "{\"env\": {\"" HEADERS "\": \"X-Team: a\"}}";
    CHECK(spisor_replace_file(ROOT "/managed/managed-settings.json", (const uint8_t *)MANAGED, strlen(MANAGED)) == SPISOR_OK);
    expect("{" LOGIN "}", "{}", "Your organization" DROPPED ", so cc cannot be used here",
           "start Claude Code with `claude`, or ask whoever manages this computer");
}

int main(void) {
    (void)remove(ROOT "/managed/managed-settings.json");
    the_address_goes_beside_the_users_headers();
    an_outer_launchs_address_is_replaced();
    what_a_header_cannot_carry_is_escaped();
    the_headers_of_the_settings_are_kept_unless_an_organization_drops_ours();
    return check_summary("own_header_test");
}
