#include <stdio.h>
#include <string.h>

#include "check.h"
#include "environment/settings_layers.h"
#include "environment/uncounted_settings.h"
#include "json_of.h"
#include "spisor/file.h"
#include "spisor/path.h"
#include "system.h"
#include "text.h"

/** @file The list of the user's settings that do not count, as a page asks for it before a start and the launch at one. */

#define ROOT SCRATCH_PATH "/uncounted"
#define PROJECT ROOT "/project"
#define USERS "/user/.claude/settings.json"
#define SHARED "/project/.claude/settings.json"
#define LOCAL "/project/.claude/settings.local.json"
#define MANAGED "/managed/managed-settings.json"
#define DOOR "http://127.0.0.1:40001"
#define SECRET "of-the-user"
#define MOST_INSTEAD 40

/** The file of the project what is said of a repository's settings is tried with. */
static const char *of_project = SHARED;

static void write_settings(const char *path, const char *variables) {
    char whole[512];
    char folder[512];
    char text[512];
    snprintf(whole, sizeof whole, ROOT "%s", path);
    snprintf(folder, sizeof folder, "%s", whole);
    *strrchr(folder, '/') = '\0';
    snprintf(text, sizeof text, "{\"env\": {%s}}", variables);
    CHECK(spisor_make_directories(folder) == SPISOR_OK);
    CHECK(spisor_replace_file(whole, (const uint8_t *)text, strlen(text)) == SPISOR_OK);
}

/** Writes settings as they are given, not their variables alone. */
static void write_whole(const char *path, const char *text) {
    char whole[512];
    snprintf(whole, sizeof whole, ROOT "%s", path);
    CHECK(spisor_replace_file(whole, (const uint8_t *)text, strlen(text)) == SPISOR_OK);
}

/** What does not count with variables set where settings, "/user/..." below ROOT, are; before a start with is_before. */
static cJSON *look(const char *environment, const char *settings, const char *variables, int is_before, cJSON **refusal) {
    static const char *const PLACES[] = {USERS, SHARED, LOCAL, MANAGED};
    cJSON *users = json_of(environment, strlen(environment));
    cJSON_AddStringToObject(users, IS_WINDOWS ? "USERPROFILE" : "HOME", ROOT "/user");
    for (size_t index = 0; index < sizeof PLACES / sizeof *PLACES; index++) {
        int is_set = strcmp(PLACES[index], settings) == 0;
        write_settings(PLACES[index], is_set && variables[0] != '{' ? variables : "");
        if (is_set && variables[0] == '{') {
            write_whole(PLACES[index], variables);
        }
    }
    claude_session session = {.environment = users, .folder = PROJECT, .managed = {.folder = ROOT "/managed"}, .loader_id = "claude-code-loader"};
    if (!is_before) {
        session.door = (front_door){DOOR, "Bearer sk-placeholder"};
        session.address = DOOR;
        session.upstream = "https://models.example";
    }
    cJSON *layers = claude_settings_layers(&session, refusal);
    CHECK(layers != NULL);
    cJSON *uncounted = uncounted_settings(&session, layers, refusal);
    cJSON_Delete(layers);
    cJSON_Delete(users);
    return uncounted;
}

/** Expects the entries to be "<name>: <instead>", one after the other, and each to name the file at settings. */
static void expect_uncounted(const char *environment, const char *settings, const char *variables, int is_before, const char *expected) {
    cJSON *refusal = NULL;
    cJSON *uncounted = look(environment, settings, variables, is_before, &refusal);
    char found[512] = "";
    const cJSON *entry;
    CHECK(uncounted != NULL && refusal == NULL);
    cJSON_ArrayForEach(entry, uncounted) {
        const char *instead = json_text(entry, "instead");
        size_t length = strlen(found);
        snprintf(found + length, sizeof found - length, "%s%s: %s", length == 0 ? "" : "; ", json_text(entry, "name"), instead);
        CHECK(strlen(instead) <= MOST_INSTEAD);
        CHECK(strstr(json_text(entry, "file"), settings[0] == '\0' ? "your environment" : "settings") != NULL);
        CHECK(cJSON_IsTrue(member(entry, "isManaged")) == (strcmp(settings, MANAGED) == 0));
    }
    check_text(found, expected, variables);
    char *text = cJSON_PrintUnformatted(uncounted);
    CHECK(strstr(text, SECRET) == NULL);
    cJSON_free(text);
    cJSON_Delete(refusal);
    cJSON_Delete(uncounted);
}

static void expect_refused(const char *settings, const char *variables, int is_before, int is_managed) {
    cJSON *refusal = NULL;
    cJSON *uncounted = look("{}", settings, variables, is_before, &refusal);
    CHECK(uncounted == NULL);
    CHECK(json_text(refusal, "message") != NULL && json_text(refusal, "fix") != NULL);
    CHECK(cJSON_IsTrue(member(refusal, "isManaged")) == is_managed);
    cJSON_Delete(uncounted);
    cJSON_Delete(refusal);
}

#define SET(name) "\"" name "\": \"" SECRET "\""
#define EMPTIED(name) "\"" name "\": \"\""
#define TOLD "CLAUDE_CODE_LOADER_TOLD"
#define HANDED "CLAUDE_CODE_LOADER_ADDRESS"
#define HOST "CLAUDE_CODE_PROVIDER_MANAGED_BY_HOST"

static void what_does_not_count_is_listed_with_what_holds(void) {
    static const char *const LOGIN = "{" SET("ANTHROPIC_API_KEY") "}";
    static const char *const PROXIED = "{\"HTTPS_PROXY\": \"http://proxy.example\"}";
    for (int is_before = 0; is_before <= 1; is_before++) {
        expect_uncounted("{}", of_project, SET(TOLD) ", " SET(HOST), is_before, TOLD ": what cc sets itself; " HOST ": what cc sets itself");
        expect_uncounted("{}", of_project, SET(HANDED), is_before, HANDED ": what cc sets itself");
        expect_uncounted("{}", MANAGED, SET(HOST), is_before, HOST ": what cc sets itself");
        expect_uncounted("{}", USERS, SET("ANTHROPIC_MODEL") ", " SET("NO_PROXY") ", " SET("ANTHROPIC_CUSTOM_HEADERS"), is_before, "");
        expect_uncounted("{}", USERS, SET("HTTPS_PROXY"), is_before, "");
        expect_uncounted(LOGIN, of_project, SET("HTTPS_PROXY"), is_before, "");
        expect_uncounted(LOGIN, USERS, EMPTIED("ANTHROPIC_AUTH_TOKEN"), is_before, "");
    }
    expect_uncounted("{}", USERS, EMPTIED("ANTHROPIC_AUTH_TOKEN"), 0, "ANTHROPIC_AUTH_TOKEN: the front door's token");
    expect_uncounted("{}", of_project, SET("HTTPS_PROXY") ", " EMPTIED("HTTP_PROXY"), 0, "HTTPS_PROXY: no proxy");
    expect_uncounted(PROXIED, of_project, SET("ALL_PROXY") ", " SET("NO_PROXY"), 0,
                     "ALL_PROXY: the proxy you set yourself; NO_PROXY: the exceptions you set yourself");
    expect_uncounted("{}", of_project, SET("NO_PROXY"), 0, "");
}

/** Told that a host decides, Claude Code takes no model from an organization, and with a login of the user's own it does. */
static void models_an_organization_sets_are_listed(void) {
    static const char MODELS[] = "{\"model\": \"" SECRET "\", \"fallbackModel\": [\"" SECRET "\"], \"modelPicker\": {}, "
                                 "\"modelOverrides\": {}, \"availableModels\": [\"" SECRET "\"]}";
    static const char HELD[] = "model: the models cc starts with; fallbackModel: the models cc starts with; "
                               "modelPicker: the models cc starts with; modelOverrides: the models cc starts with";
    expect_uncounted("{}", MANAGED, MODELS, 0, HELD);
    expect_uncounted("{}", MANAGED, MODELS, 1, "");
    expect_uncounted("{" SET("ANTHROPIC_API_KEY") "}", MANAGED, MODELS, 0, "");
    expect_uncounted("{}", USERS, MODELS, 0, "");
}

static void a_login_by_profile_or_federation_is_listed(void) {
    static const char TOKEN[] = "ANTHROPIC_PROFILE: the front door's token";
    static const char *const FEDERATED = "{" SET("ANTHROPIC_FEDERATION_RULE_ID") ", " SET("ANTHROPIC_ORGANIZATION_ID") "}";
    expect_uncounted("{" SET("ANTHROPIC_PROFILE") "}", "", "", 0, TOKEN);
    expect_uncounted("{" SET("ANTHROPIC_PROFILE") "}", "", "", 1, "");
    expect_uncounted("{" SET("ANTHROPIC_PROFILE") ", " SET("ANTHROPIC_API_KEY") "}", "", "", 0, "");
    expect_uncounted(FEDERATED, "", "", 0, "ANTHROPIC_FEDERATION_RULE_ID: the front door's token");
    expect_uncounted("{}", of_project, SET("ANTHROPIC_PROFILE"), 0, TOKEN);
    expect_uncounted("{}", USERS, EMPTIED("ANTHROPIC_PROFILE"), 0, "");
}

static void before_a_start_what_depends_on_it_is_left_out(void) {
    expect_uncounted("{}", USERS, EMPTIED("ANTHROPIC_AUTH_TOKEN"), 1, "");
    expect_uncounted("{}", of_project, SET("HTTPS_PROXY"), 1, "");
    expect_uncounted("{\"ANTHROPIC_BASE_URL\": \"https://gateway.example\"}", USERS, "", 1, "");
}

static void settings_that_start_nothing_are_refused_and_told_apart(void) {
    for (int is_before = 0; is_before <= 1; is_before++) {
        expect_refused(USERS, "\"ANTHROPIC_BASE_URL\": \"https://gateway.example\"", is_before, 0);
        expect_refused(of_project, "\"CLAUDE_CODE_USE_BEDROCK\": \"1\"", is_before, 0);
        expect_refused(MANAGED, "\"ANTHROPIC_BASE_URL\": \"https://gateway.example\"", is_before, 1);
        expect_refused(MANAGED, "\"CLAUDE_CODE_USE_BEDROCK\": \"1\"", is_before, 1);
        expect_refused(MANAGED, "\"NO_PROXY\": \"a.example\", \"HTTPS_PROXY\": \"http://proxy.example\"", is_before, 1);
    }
    expect_refused(MANAGED, EMPTIED("ANTHROPIC_AUTH_TOKEN"), 0, 1);
}

/** Its token goes before every other login, so nobody signed in there asks the front door. */
static void a_sign_in_to_a_gateway_starts_nothing(void) {
    static const char *const SET_SO[] = {"{\"forceLoginMethod\": \"gateway\"}", "{\"forceLoginGatewayUrl\": \"https://gateway.example\"}"};
    for (size_t index = 0; index < sizeof SET_SO / sizeof *SET_SO; index++) {
        expect_refused(MANAGED, SET_SO[index], 0, 1);
        expect_refused(MANAGED, SET_SO[index], 1, 1);
        expect_refused(USERS, SET_SO[index], 0, 0);
        expect_uncounted("{}", of_project, SET_SO[index], 0, "");
    }
    expect_uncounted("{}", MANAGED, "{\"forceLoginMethod\": \"console\", \"forceLoginGatewayUrl\": \"\"}", 0, "");
}

int main(void) {
    static const char *const FILES[] = {SHARED, LOCAL};
    for (size_t index = 0; index < sizeof FILES / sizeof *FILES; index++) {
        of_project = FILES[index];
        what_does_not_count_is_listed_with_what_holds();
        models_an_organization_sets_are_listed();
        a_login_by_profile_or_federation_is_listed();
        before_a_start_what_depends_on_it_is_left_out();
        settings_that_start_nothing_are_refused_and_told_apart();
        a_sign_in_to_a_gateway_starts_nothing();
    }
    return check_summary("uncounted_settings_test");
}
