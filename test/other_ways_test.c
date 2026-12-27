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

#define PROXY "http://proxy.example:3128"
#define WITHOUT_HERE " without 127.0.0.1, so that Claude Code asks your proxy for claude-code-proxy"

/** Expects Claude Code to be started with exceptions under name. */
static void expect_exceptions(const char *variables, const char *name, const char *exceptions) {
    cJSON *refusal = NULL;
    cJSON *started = start(&(launch){.variables = variables}, &refusal);
    const char *found = spisor_program_variable(started, name);
    check_text(found == NULL ? "none" : found, exceptions, variables);
    cJSON_Delete(refusal);
    cJSON_Delete(started);
}

/** Claude Code sends a request to this computer to the proxy as well, its address and token with it. */
static void the_front_door_is_reached_without_the_users_proxy(void) {
    static const struct {
        const char *variables;
        const char *exceptions;
    } CASES[] = {{"{\"HTTPS_PROXY\": \"" PROXY "\"}", "127.0.0.1"},
                 {"{}", "127.0.0.1"},
                 {"{\"NO_PROXY\": \"\"}", "127.0.0.1"},
                 {"{\"NO_PROXY\": \"intranet.example,.local\"}", "intranet.example,.local,127.0.0.1"},
                 {"{\"no_proxy\": \"a.example b.example\"}", "a.example b.example,127.0.0.1"},
                 {"{\"NO_PROXY\": \"a.example, 127.0.0.1\"}", "a.example, 127.0.0.1"},
                 {"{\"NO_PROXY\": \"10.127.0.0.1,127.0.0.10\"}", "10.127.0.0.1,127.0.0.10,127.0.0.1"},
                 {"{\"NO_PROXY\": \"*\"}", "*"}};
    for (size_t index = 0; index < sizeof CASES / sizeof *CASES; index++) {
        expect_exceptions(CASES[index].variables, "NO_PROXY", CASES[index].exceptions);
        expect_exceptions(CASES[index].variables, "no_proxy", CASES[index].exceptions);
    }
    if (!IS_WINDOWS) {
        expect_exceptions("{\"NO_PROXY\": \"a.example\", \"no_proxy\": \"b.example\"}", "NO_PROXY", "a.example,127.0.0.1");
        expect_exceptions("{\"NO_PROXY\": \"a.example\", \"no_proxy\": \"b.example\"}", "no_proxy", "b.example,127.0.0.1");
        expect_exceptions("{\"NO_PROXY\": \"a.example\", \"no_proxy\": \"\"}", "NO_PROXY", "a.example,127.0.0.1");
        expect_exceptions("{\"NO_PROXY\": \"a.example\", \"no_proxy\": \"\"}", "no_proxy", "a.example,127.0.0.1");
        expect_exceptions("{\"NO_PROXY\": \"\", \"no_proxy\": \"b.example\"}", "NO_PROXY", "b.example,127.0.0.1");
        expect_exceptions("{\"NO_PROXY\": \"\", \"no_proxy\": \"b.example\"}", "no_proxy", "b.example,127.0.0.1");
    }
}

/** Expects Claude Code to be started with exceptions where settings, its `--settings`, set some. */
static void expect_settled_exceptions(const char *variables, const char *settings, const char *exceptions) {
    cJSON *refusal = NULL;
    cJSON *started = start(&(launch){.variables = variables, .arguments = {"--settings", settings}}, &refusal);
    const char *found = spisor_program_variable(started, "NO_PROXY");
    check_text(found == NULL ? "none" : found, exceptions, settings);
    cJSON_Delete(refusal);
    cJSON_Delete(started);
}

/** This program's own settings put this computer behind what the user's say, so nothing of theirs is refused. */
static void the_exceptions_of_the_settings_are_kept(void) {
    static const char *const PROXIED = "{\"HTTPS_PROXY\": \"" PROXY "\", \"NO_PROXY\": \"b.example\"}";
    expect_settled_exceptions(PROXIED, "{\"env\": {\"NO_PROXY\": \"a.example\"}}", "a.example,127.0.0.1");
    expect_settled_exceptions(PROXIED, "{\"env\": {\"NO_PROXY\": \"\"}}", "127.0.0.1");
    expect_settled_exceptions(PROXIED, "{\"env\": {\"HTTPS_PROXY\": \"\"}}", "b.example,127.0.0.1");
    expect_settled_exceptions("{}", "{\"env\": {\"NO_PROXY\": \"a.example\", \"HTTPS_PROXY\": \"" PROXY "\"}}", "a.example,127.0.0.1");
}

/** What an organization sets wins over this program's own settings too. */
static void an_organization_that_sends_the_front_door_to_a_proxy_is_refused(void) {
    static const char *const PROXIES[] = {"HTTPS_PROXY", "https_proxy", "HTTP_PROXY", "http_proxy", "ALL_PROXY", "all_proxy"};
    static const char *const NAMES[] = {"NO_PROXY", "no_proxy"};
    char variables[128];
    char managed[256];
    char message[256];
    for (size_t name = 0; name < sizeof NAMES / sizeof *NAMES; name++) {
        snprintf(message, sizeof message, "Your organization sets %s" WITHOUT_HERE ", so cc cannot be used here", NAMES[IS_WINDOWS ? 0 : name]);
        for (size_t proxy = 0; proxy < sizeof PROXIES / sizeof *PROXIES; proxy++) {
            snprintf(variables, sizeof variables, "{\"%s\": \"" PROXY "\"}", PROXIES[proxy]);
            snprintf(managed, sizeof managed, "{\"%s\": \"a.example\"}", NAMES[name]);
            expect(&(launch){.variables = variables, .managed = managed}, message, WITH_CLAUDE ", or ask whoever manages this computer",
                   "a proxy of the user's");
            snprintf(managed, sizeof managed, "{\"%s\": \"\", \"%s\": \"" PROXY "\"}", NAMES[name], PROXIES[proxy]);
            expect(&(launch){.managed = managed}, message, WITH_CLAUDE ", or ask whoever manages this computer", "one of its own");
            snprintf(managed, sizeof managed, "{\"%s\": \"a.example\", \"%s\": \"\"}", NAMES[name], PROXIES[proxy]);
            expect(&(launch){.variables = variables, .managed = managed}, NULL, NULL, "a proxy switched off");
        }
        snprintf(managed, sizeof managed, "{\"%s\": \"a.example\"}", NAMES[name]);
        expect(&(launch){.managed = managed}, NULL, NULL, "no proxy");
        snprintf(managed, sizeof managed, "{\"%s\": \"a.example,127.0.0.1\", \"HTTPS_PROXY\": \"" PROXY "\"}", NAMES[name]);
        expect(&(launch){.managed = managed}, NULL, NULL, "this computer among them");
    }
    expect(&(launch){.managed = "{\"HTTPS_PROXY\": \"" PROXY "\"}"}, NULL, NULL, "a proxy alone");
}

int main(void) {
    another_service_is_refused();
    what_asks_no_other_service_starts();
    the_front_door_is_reached_without_the_users_proxy();
    the_exceptions_of_the_settings_are_kept();
    an_organization_that_sends_the_front_door_to_a_proxy_is_refused();
    return check_summary("other_ways_test");
}
