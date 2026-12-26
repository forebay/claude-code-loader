#include "check.h"
#include "claude.h"
#include "environment/environment.h"
#include "json_of.h"
#include "program/environment.h"
#include "spisor/file.h"
#include "system.h"
#include "text.h"

/**
 * @file
 * What has Claude Code go past the front door without another address is refused in the user's variables and in every kind
 * of settings. Which settings count is settings_layers_test's.
 */

#define MOST_ARGUMENTS 5
#define ROOT SCRATCH_PATH "/other-ways"
#define DOOR "http://127.0.0.1:40001"
#define MANAGED_FILE ROOT "/managed/managed-settings.json"
#define WITH_CLAUDE "start Claude Code with `claude`"
#define ANOTHER_SERVICE ", with which Claude Code asks another service, past claude-code-proxy"

/** One launch: its variables, the `env` of an organization's settings, and what follows `cc`. */
typedef struct launch {
    const char *variables;
    const char *managed;
    const char *arguments[MOST_ARGUMENTS];
} launch;

static size_t count_arguments(const launch *given) {
    size_t count = 0;
    while (count < MOST_ARGUMENTS && given->arguments[count] != NULL) {
        count++;
    }
    return count;
}

static void write_managed(const char *variables) {
    char text[512];
    snprintf(text, sizeof text, "{\"env\": %s}", variables == NULL ? "{}" : variables);
    CHECK(spisor_make_directories(ROOT "/managed") == SPISOR_OK);
    CHECK(spisor_replace_file(MANAGED_FILE, (const uint8_t *)text, strlen(text)) == SPISOR_OK);
}

/** What Claude Code is started with, freed; NULL with *refusal set when nothing is started. */
static cJSON *start(const launch *given, cJSON **refusal) {
    const char *text = given->variables == NULL ? "{}" : given->variables;
    cJSON *variables = json_of(text, strlen(text));
    claude_models models;
    cJSON_AddStringToObject(variables, IS_WINDOWS ? "USERPROFILE" : "HOME", ROOT "/user");
    claude_session session = {.environment = variables,
                              .folder = ROOT "/project",
                              .arguments = given->arguments,
                              .argument_count = count_arguments(given),
                              .managed = {ROOT "/managed", {NULL, NULL}, {NULL, NULL}},
                              .loader_id = "claude-code-loader",
                              .door = {DOOR, "Bearer sk-placeholder"},
                              .address = DOOR,
                              .cache = ROOT "/cache"};
    write_managed(given->managed);
    cJSON *started = claude_environment(&session, &models, refusal);
    CHECK((started == NULL) == (*refusal != NULL));
    claude_models_end(&models);
    cJSON_Delete(variables);
    return started;
}

/** Expects the launch to be refused with message and fix, or to start for NULL. */
static void expect(const launch *given, const char *message, const char *fix, const char *label) {
    cJSON *refusal = NULL;
    cJSON *started = start(given, &refusal);
    check_text(refusal == NULL ? "started" : json_text(refusal, "message"), message == NULL ? "started" : message, label);
    check_text(refusal == NULL ? "started" : json_text(refusal, "fix"), fix == NULL ? "started" : fix, label);
    cJSON_Delete(refusal);
    cJSON_Delete(started);
}

static void expect_service_refused(const char *name, const char *value) {
    char variables[128];
    char settings[160];
    char message[256];
    char fix[256];
    snprintf(variables, sizeof variables, "{\"%s\": \"%s\"}", name, value);
    snprintf(settings, sizeof settings, "{\"env\": %s}", variables);
    snprintf(message, sizeof message, "%s is set" ANOTHER_SERVICE ", so nothing was started", name);
    snprintf(fix, sizeof fix, "unset %s, or " WITH_CLAUDE, name);
    expect(&(launch){.variables = variables}, message, fix, "a variable");
    snprintf(message, sizeof message, "the --settings argument sets %s" ANOTHER_SERVICE ", so nothing was started", name);
    snprintf(fix, sizeof fix, "take %s out of the --settings argument", name);
    expect(&(launch){.arguments = {"--settings", settings}}, message, fix, "settings");
    snprintf(message, sizeof message, "a --settings behind -- sets %s" ANOTHER_SERVICE ", and whether Claude Code goes by it or "
             "takes it for a word of the prompt cannot be told, so nothing was started", name);
    snprintf(fix, sizeof fix, "take %s out of every --settings, or leave it out of the prompt", name);
    expect(&(launch){.arguments = {"--", "--settings", settings}}, message, fix, "behind --");
    snprintf(message, sizeof message, "a --settings beside an option cc does not know sets %s" ANOTHER_SERVICE ", and whether "
             "Claude Code goes by it cannot be told, so nothing was started", name);
    snprintf(fix, sizeof fix, "take %s out of every --settings, or leave the option cc does not know out", name);
    expect(&(launch){.arguments = {"--settings", settings, "--of-tomorrow", "--settings", "hello"}}, message, fix, "unsure");
    snprintf(message, sizeof message, "Your organization sets %s" ANOTHER_SERVICE ", so cc cannot be used here", name);
    expect(&(launch){.managed = variables}, message, WITH_CLAUDE ", or ask whoever manages this computer", "an organization");
}

static void another_service_is_refused(void) {
    static const char *const SWITCHES[] = CLAUDE_OTHER_SERVICES;
    for (size_t index = 0; index < sizeof SWITCHES / sizeof *SWITCHES; index++) {
        expect_service_refused(SWITCHES[index], "1");
        expect_service_refused(SWITCHES[index], " True ");
    }
    expect_service_refused("ANTHROPIC_UNIX_SOCKET", "/invented.sock");
    expect(&(launch){.variables = "{\"CLAUDE_CODE_USE_BEDROCK\": \"1\"}",
                     .arguments = {"--settings", "{\"env\": {\"CLAUDE_CODE_USE_BEDROCK\": \"0\"}}"}},
           "CLAUDE_CODE_USE_BEDROCK is set" ANOTHER_SERVICE ", so nothing was started",
           "unset CLAUDE_CODE_USE_BEDROCK, or " WITH_CLAUDE, "each place counts");
}

static void what_asks_no_other_service_starts(void) {
    static const char *const STARTED[] = {
        "{\"CLAUDE_CODE_USE_BEDROCK\": \"0\"}", "{\"CLAUDE_CODE_USE_BEDROCK\": \"\"}", "{\"CLAUDE_CODE_USE_BEDROCK\": \"false\"}",
        "{\"ANTHROPIC_UNIX_SOCKET\": \"\"}", "{\"ANTHROPIC_BEDROCK_BASE_URL\": \"https://gateway.example\"}",
        "{\"ANTHROPIC_VERTEX_BASE_URL\": \"https://gateway.example\"}", "{\"CLAUDE_CODE_USE_GATEWAY\": \"1\"}"};
    for (size_t index = 0; index < sizeof STARTED / sizeof *STARTED; index++) {
        expect(&(launch){.variables = STARTED[index]}, NULL, NULL, STARTED[index]);
        expect(&(launch){.managed = STARTED[index]}, NULL, NULL, STARTED[index]);
    }
}

int main(void) {
    another_service_is_refused();
    what_asks_no_other_service_starts();
    return check_summary("other_ways_test");
}
