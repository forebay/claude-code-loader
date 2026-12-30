#include <stdio.h>
#include <string.h>

#include "check.h"
#include "environment/settings_layers.h"
#include "json_of.h"
#include "spisor/file.h"
#include "spisor/path.h"
#include "start_overruled.h"
#include "system.h"
#include "text.h"

/** @file What a session starts with where something else than the user's own settings.json says it. */

#define ROOT SCRATCH_PATH "/start-overruled"
#define PROJECT ROOT "/project"
#define MODEL(name) "{\"model\": \"" name "\"}"
#define MODE(name) "{\"permissions\": {\"defaultMode\": \"" name "\"}}"
#define NAMED(name) "{\"env\": {\"ANTHROPIC_MODEL\": \"" name "\"}}"

enum { USERS, SHARED, LOCAL, MANAGED, FILE_COUNT };

static const char *const FILES[FILE_COUNT] = {"/user/.claude/settings.json", "/project/.claude/settings.json",
                                              "/project/.claude/settings.local.json", "/managed/managed-settings.json"};

/** What each of FILES holds, NULL for nothing, and the variables of the user. */
typedef struct told {
    const char *files[FILE_COUNT];
    const char *environment;
    int has_own_login;
} told;

static void write_settings(const char *path, const char *text) {
    char whole[512];
    char folder[512];
    snprintf(whole, sizeof whole, ROOT "%s", path);
    snprintf(folder, sizeof folder, "%s", whole);
    *strrchr(folder, '/') = '\0';
    CHECK(spisor_make_directories(folder) == SPISOR_OK);
    CHECK(spisor_replace_file(whole, (const uint8_t *)text, strlen(text)) == SPISOR_OK);
}

/** file from the test's folder on, with the slashes the test writes. */
static const char *below_root(const char *file) {
    static char below[512];
    snprintf(below, sizeof below, "%s", strstr(file, "start-overruled") + strlen("start-overruled"));
    for (char *slash = strchr(below, '\\'); IS_WINDOWS && slash != NULL; slash = strchr(slash, '\\')) {
        *slash = '/';
    }
    return below;
}

/** "<value> by <variable> in <file below ROOT>", with "off " before a mode that is switched off. */
static void say(char *said, size_t size, const cJSON *overruling) {
    const char *file = json_text(overruling, "file");
    const char *variable = json_text(overruling, "variable");
    int is_managed = cJSON_IsTrue(member(overruling, "isManaged"));
    snprintf(said, size, "%s%s%s%s%s%s", cJSON_IsTrue(member(overruling, "isOff")) ? "off " : "", json_text(overruling, "value"),
             variable == NULL ? "" : " by ", variable == NULL ? "" : variable, is_managed ? " managed" : "",
             file == NULL ? "" : below_root(file));
}

static void expect(const told *given, const char *model, const char *mode, const char *label) {
    char said[1024];
    const char *const names[2] = {"model", "mode"};
    const char *const expected[2] = {model, mode};
    const char *environment = given->environment == NULL ? "{}" : given->environment;
    cJSON *variables = json_of(environment, strlen(environment));
    cJSON *refusal = NULL;
    cJSON_AddStringToObject(variables, IS_WINDOWS ? "USERPROFILE" : "HOME", ROOT "/user");
    for (size_t index = 0; index < FILE_COUNT; index++) {
        write_settings(FILES[index], given->files[index] == NULL ? "{}" : given->files[index]);
    }
    const claude_session session = {.environment = variables, .folder = PROJECT, .managed = {.folder = ROOT "/managed"},
                                    .loader_id = "claude-code-loader"};
    cJSON *layers = claude_settings_layers(&session, &refusal);
    CHECK(layers != NULL);
    cJSON *overruled = start_overruled(variables, layers, given->has_own_login);
    CHECK(overruled != NULL);
    for (size_t index = 0; index < 2; index++) {
        const cJSON *overruling = member(overruled, names[index]);
        CHECK(overruling != NULL);
        if (cJSON_IsNull(overruling)) {
            snprintf(said, sizeof said, "nothing");
        } else {
            say(said, sizeof said, overruling);
        }
        check_text(said, expected[index], label);
    }
    cJSON_Delete(overruled);
    cJSON_Delete(layers);
    cJSON_Delete(variables);
}

static void the_file_that_ranks_highest_is_named(void) {
    expect(&(told){.files = {MODEL("opus"), "{\"other\": 1}"}}, "nothing", "nothing", "the user's alone");
    expect(&(told){.files = {MODEL("opus"), MODEL("haiku")}},
           "haiku/project/.claude/settings.json", "nothing", "the project's");
    expect(&(told){.files = {NULL, MODEL("haiku"), MODEL("sonnet")}},
           "sonnet/project/.claude/settings.local.json", "nothing", "the local one");
    expect(&(told){.files = {MODE("plan"), MODE("acceptEdits"), NULL, MODE("dontAsk")}},
           "nothing", "dontAsk managed/managed/managed-settings.json", "the organization's");
    expect(&(told){.files = {MODEL("opus"), "{\"model\": null, \"permissions\": {\"defaultMode\": 7}}"}},
           "nothing", "nothing", "no text");
}

/** Claude Code takes neither from a project, whose repository would lift the user's guard with it. */
static void a_project_cannot_have_nobody_asked(void) {
    expect(&(told){.files = {MODE("plan"), MODE("bypassPermissions"), MODE("auto")}},
           "nothing", "nothing", "over the user's");
    expect(&(told){.files = {MODE("plan"), MODE("acceptEdits"), MODE("auto")}},
           "nothing", "acceptEdits/project/.claude/settings.json", "over another of the project's");
    expect(&(told){.files = {MODE("plan"), NULL, NULL, MODE("auto")}},
           "nothing", "auto managed/managed/managed-settings.json", "managed");
}

static void a_managed_model_counts_with_a_login_alone(void) {
    expect(&(told){.files = {MODEL("opus"), NULL, NULL, MODEL("haiku")}}, "nothing", "nothing", "without a login");
    expect(&(told){.files = {MODEL("opus"), NULL, NULL, MODEL("haiku")}, .has_own_login = 1},
           "haiku managed/managed/managed-settings.json", "nothing", "with one");
}

static void a_variable_goes_before_every_setting(void) {
    static const char *const IN_ENVIRONMENT = "{\"ANTHROPIC_MODEL\": \"fable\"}";
    expect(&(told){.files = {MODEL("opus"), MODEL("haiku")}, .environment = IN_ENVIRONMENT},
           "fable by ANTHROPIC_MODEL", "nothing", "in the environment");
    expect(&(told){.files = {NAMED("sonnet"), MODEL("haiku")}, .environment = IN_ENVIRONMENT},
           "sonnet by ANTHROPIC_MODEL/user/.claude/settings.json", "nothing", "in a file");
    expect(&(told){.files = {MODEL("opus")}, .environment = "{\"ANTHROPIC_MODEL\": \"\"}"},
           "nothing", "nothing", "an empty one");
}

static void what_is_switched_off_is_no_start(void) {
    static const char NO_AUTO[] = "{\"permissions\": {\"disableAutoMode\": \"disable\"}}";
    static const char NO_BYPASS[] = "{\"permissions\": {\"disableBypassPermissionsMode\": \"disable\"}}";
    expect(&(told){.files = {MODE("auto"), NO_AUTO}}, "nothing", "off auto/project/.claude/settings.json", "auto");
    expect(&(told){.files = {MODE("auto"), NO_BYPASS}}, "nothing", "nothing", "auto beside the other switch");
    expect(&(told){.files = {MODE("bypassPermissions"), NULL, NULL, NO_BYPASS}}, "nothing",
           "off bypassPermissions managed/managed/managed-settings.json", "bypass");
    expect(&(told){.files = {MODE("plan"), NO_AUTO}}, "nothing", "nothing", "a mode nobody switched off");
    expect(&(told){.files = {"{\"permissions\": {\"defaultMode\": \"auto\", \"disableAutoMode\": \"disable\"}}"}}, "nothing",
           "off auto/user/.claude/settings.json", "by the user's own file");
}

int main(void) {
    the_file_that_ranks_highest_is_named();
    a_project_cannot_have_nobody_asked();
    a_managed_model_counts_with_a_login_alone();
    a_variable_goes_before_every_setting();
    what_is_switched_off_is_no_start();
    return check_summary("start_overruled_test");
}
