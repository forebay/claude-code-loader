#include <stdio.h>
#include <string.h>

#include "check.h"
#include "environment/environment.h"
#include "environment/session_settings.h"
#include "environment/settings_arguments.h"
#include "json_of.h"
#include "program/environment.h"
#include "spisor/allocation.h"
#include "spisor/file.h"
#include "spisor/path.h"
#include "system.h"
#include "text.h"

/**
 * @file
 * What Claude Code is handed in place of the user's `--settings`, and what it is started with since it takes less from its
 * settings then.
 */

#define ROOT SCRATCH_PATH "/session-settings"
#define PROJECT ROOT "/project"
#define DOOR "http://127.0.0.1:40001"
#define TOLD "CLAUDE_CODE_LOADER_TOLD"
#define HOST "CLAUDE_CODE_PROVIDER_MANAGED_BY_HOST"
#define MOST_ARGUMENTS 5
#define LOGIN "\"ANTHROPIC_API_KEY\": \"of-the-user\""

#if defined(_WIN32)
#define USER_NUMBER 0U
#define OWN_FOLDER "claude%.0u"
#else
#include <unistd.h>
#define USER_NUMBER ((unsigned)getuid())
#define OWN_FOLDER "claude-%u"
#endif

typedef struct launch {
    const char *variables;
    const char *arguments[MOST_ARGUMENTS];
} launch;

/** What one launch came to: the environment, the lines for the user and the settings Claude Code is handed. */
typedef struct outcome {
    cJSON *environment;
    cJSON *lines;
    cJSON *settings;
    cJSON *refusal;
} outcome;

static void write_text(const char *path, const char *text) {
    char folder[512];
    snprintf(folder, sizeof folder, "%s", path);
    *strrchr(folder, '/') = '\0';
    CHECK(spisor_make_directories(folder) == SPISOR_OK);
    CHECK(spisor_replace_file(path, (const uint8_t *)text, strlen(text)) == SPISOR_OK);
}

static outcome start(const launch *given) {
    const char *text = given->variables == NULL ? "{}" : given->variables;
    cJSON *users = json_of(text, strlen(text));
    cJSON *ours = json_of("{\"" TOLD "\": \"[]\"}", strlen("{\"" TOLD "\": \"[]\"}"));
    claude_models models;
    outcome came = {NULL, NULL, NULL, NULL};
    size_t count = 0;
    while (count < MOST_ARGUMENTS && given->arguments[count] != NULL) {
        count++;
    }
    cJSON_AddStringToObject(users, IS_WINDOWS ? "USERPROFILE" : "HOME", ROOT "/user");
    claude_session session = {.environment = users,
                              .folder = PROJECT,
                              .arguments = given->arguments,
                              .argument_count = count,
                              .managed = {ROOT "/managed", {NULL, NULL}, {NULL, NULL}},
                              .loader_id = "claude-code-loader",
                              .door = {DOOR, "Bearer sk-placeholder"},
                              .address = DOOR,
                              .upstream = "https://models.example",
                              .cache = ROOT "/cache"};
    came.environment = claude_environment(&session, &models, &came.refusal);
    if (came.environment != NULL) {
        came.settings = session_settings(&session, models.given_settings, came.environment, ours, &came.refusal);
    }
    came.lines = cJSON_Duplicate(models.lines, 1);
    claude_models_end(&models);
    cJSON_Delete(ours);
    cJSON_Delete(users);
    return came;
}

static void forget(outcome *came) {
    cJSON_Delete(came->environment);
    cJSON_Delete(came->lines);
    cJSON_Delete(came->settings);
    cJSON_Delete(came->refusal);
}

static const char *or_unset(const char *text) {
    return text == NULL ? "unset" : text;
}

static void expect_set(const launch *given, const char *name, const char *expected, const char *label) {
    outcome came = start(given);
    check_text(or_unset(cJSON_GetStringValue(member(member(came.settings, "env"), name))), expected, label);
    forget(&came);
}

static void expect_variable(const launch *given, const char *name, const char *expected, const char *label) {
    outcome came = start(given);
    check_text(or_unset(spisor_program_variable(came.environment, name)), expected, label);
    forget(&came);
}

static void whom_claude_code_asks_is_settled(void) {
    static const char *const EMPTIED[] = {"CLAUDE_CODE_USE_BEDROCK", "CLAUDE_CODE_USE_VERTEX", "CLAUDE_CODE_USE_FOUNDRY",
                                          "CLAUDE_CODE_USE_MANTLE", "CLAUDE_CODE_USE_ANTHROPIC_AWS",
                                          "CLAUDE_CODE_USE_ANTHROPIC_GOOGLE_CLOUD", "ANTHROPIC_UNIX_SOCKET"};
    const launch bare = {0};
    const launch proxied = {.variables = "{\"NO_PROXY\": \"a.example\"}"};
    for (size_t index = 0; index < sizeof EMPTIED / sizeof *EMPTIED; index++) {
        expect_set(&bare, EMPTIED[index], "", EMPTIED[index]);
    }
    expect_set(&bare, "ANTHROPIC_BASE_URL", DOOR, "the address");
    expect_set(&proxied, "NO_PROXY", "a.example,127.0.0.1", "no proxy");
    expect_set(&proxied, "no_proxy", "a.example,127.0.0.1", "no proxy in lower case");
    expect_set(&(launch){.variables = "{" LOGIN "}"}, "ANTHROPIC_CUSTOM_HEADERS", "x-claude-code-proxy-upstream: https://models.example",
               "where the login may go");
    expect_set(&bare, TOLD, "[]", "what is ours alone");
}

static void what_the_user_gives_is_kept_but_for_that(void) {
    static const char GIVEN[] = "{\"model\": \"opus\", \"hooks\": {\"Stop\": []}, \"big\": 12345678901, "
                                "\"env\": {\"MINE\": \"a\", \"" TOLD "\": \"forged\", \"CLAUDE_CODE_USE_VERTEX\": \"0\"}}";
    outcome came = start(&(launch){.arguments = {"--settings", GIVEN}});
    const cJSON *variables = member(came.settings, "env");
    check_text(or_unset(json_text(came.settings, "model")), "opus", "a member");
    CHECK(cJSON_IsArray(member(member(came.settings, "hooks"), "Stop")));
    CHECK(cJSON_GetNumberValue(member(came.settings, "big")) == 12345678901.0);
    check_text(or_unset(json_text(variables, "MINE")), "a", "a variable");
    check_text(or_unset(json_text(variables, TOLD)), "[]", "one of ours");
    check_text(or_unset(json_text(variables, "CLAUDE_CODE_USE_VERTEX")), "", "a switch");
    forget(&came);
    write_text(PROJECT "/given.json", GIVEN);
    came = start(&(launch){.arguments = {"--settings=given.json"}});
    check_text(or_unset(json_text(came.settings, "model")), "opus", "of a file");
    forget(&came);
    came = start(&(launch){.arguments = {"--settings", "{\"env\": 5}"}});
    check_text(or_unset(json_text(member(came.settings, "env"), "ANTHROPIC_BASE_URL")), DOOR, "variables that are none");
    forget(&came);
}

static void every_spelling_of_a_variable_is_replaced_where_it_is_one(void) {
    outcome came = start(&(launch){.arguments = {"--settings", "{\"env\": {\"No_Proxy\": \"x\", \"claude_code_loader_told\": \"x\"}}"}});
    const cJSON *variables = member(came.settings, "env");
    CHECK((member(variables, "claude_code_loader_told") == NULL) == IS_WINDOWS);
    CHECK((member(variables, "No_Proxy") == NULL) == IS_WINDOWS);
    forget(&came);
}

/** The folder the segments name as a rule writes it. */
static void write_as_rule(char *folder, const char *parent, const char *name) {
    const char *segments[2] = {parent, name};
    char *joined = spisor_path_join(IS_WINDOWS, segments, 2);
    const char *from = joined + (IS_WINDOWS ? 2 : 0);
    if (IS_WINDOWS) {
        *folder++ = '/';
        *folder++ = (char)(joined[0] | 0x20);
    }
    for (; *from != '\0'; from++) {
        if (*from == '[' || *from == ']') {
            *folder++ = '\\';
        }
        *folder++ = *from == '\\' ? '/' : *from;
    }
    *folder = '\0';
    spisor_memory_release(joined);
}

/** A path behind one slash is read from the folder of the file, which is another now. */
static void rules_for_a_path_are_written_out(void) {
    static const char GIVEN[] = "{\"permissions\": {\"deny\": [\"Read(/secret/**)\", \"Read(//etc/**)\", \"Read(~/x)\", \"Bash(/bin/ls)\", 5, \"Cd(/away)\"], "
                                "\"allow\": [\"Edit(/a.txt)\", \"Read\"]}}";
    char expected[1024];
    char folder[512];
    write_as_rule(folder, PROJECT, "of [mine]");
    write_text(PROJECT "/of [mine]/given.json", GIVEN);
    outcome came = start(&(launch){.arguments = {"--settings", "of [mine]/given.json"}});
    const cJSON *rules = member(came.settings, "permissions");
    snprintf(expected, sizeof expected, "Read(/%s/secret/**)", folder);
    check_text(or_unset(cJSON_GetStringValue(cJSON_GetArrayItem(member(rules, "deny"), 0))), expected, "a rule of the folder");
    check_text(or_unset(cJSON_GetStringValue(cJSON_GetArrayItem(member(rules, "deny"), 1))), "Read(//etc/**)", "one from the root");
    check_text(or_unset(cJSON_GetStringValue(cJSON_GetArrayItem(member(rules, "deny"), 2))), "Read(~/x)", "one of the home");
    check_text(or_unset(cJSON_GetStringValue(cJSON_GetArrayItem(member(rules, "deny"), 3))), "Bash(/bin/ls)", "a command");
    snprintf(expected, sizeof expected, "Cd(/%s/away)", folder);
    check_text(or_unset(cJSON_GetStringValue(cJSON_GetArrayItem(member(rules, "deny"), 5))), expected, "a folder to change to");
    snprintf(expected, sizeof expected, "Edit(/%s/a.txt)", folder);
    check_text(or_unset(cJSON_GetStringValue(cJSON_GetArrayItem(member(rules, "allow"), 0))), expected, "one that allows");
    forget(&came);
}

/** A relative path of the sandbox is read from the folder of the file as well, and one that denies would protect nothing. */
static void paths_of_the_sandbox_are_written_out(void) {
    static const char GIVEN[] =
        "{\"sandbox\": {\"enabled\": true, \"filesystem\": {\"denyRead\": [\"./kept\", \"kept/**\", \"../kept\", \"/kept\", \"//kept\", "
        "\"~/kept\", \"~\", \"~kept\", 5], \"denyWrite\": [\"kept\"], \"allowRead\": [\"kept\"], \"allowWrite\": [\"kept\"], "
        "\"ask\": [\"kept\", {\"path\": \"kept\", \"access\": \"write\"}]}, "
        "\"credentials\": {\"files\": [{\"path\": \"kept\", \"mode\": \"deny\"}, {\"mode\": \"deny\"}]}}}";
    static const char *const DENIED[] = {"of [mine]/kept", "of [mine]/kept/**", "kept", NULL, NULL, NULL, NULL, "of [mine]/~kept"};
    static const char *const ALIKE[] = {"/kept", "//kept", "~/kept", "~"};
    static const char *const LISTS[] = {"denyWrite", "allowRead", "allowWrite", "ask"};
    write_text(PROJECT "/of [mine]/given.json", GIVEN);
    outcome came = start(&(launch){.arguments = {"--settings", "of [mine]/given.json"}});
    const cJSON *sandbox = member(came.settings, "sandbox");
    const cJSON *paths = member(sandbox, "filesystem");
    const cJSON *denied = member(paths, "denyRead");
    for (int index = 0; index < 8; index++) {
        const char *segments[2] = {PROJECT, DENIED[index] == NULL ? "" : DENIED[index]};
        char *whole = spisor_path_join(IS_WINDOWS, segments, 2);
        check_text(or_unset(cJSON_GetStringValue(cJSON_GetArrayItem(denied, index))), DENIED[index] == NULL ? ALIKE[index - 3] : whole,
                   "a path of the sandbox");
        spisor_memory_release(whole);
    }
    CHECK(cJSON_IsNumber(cJSON_GetArrayItem(denied, 8)));
    const char *kept = or_unset(cJSON_GetStringValue(cJSON_GetArrayItem(denied, 0)));
    for (size_t index = 0; index < sizeof LISTS / sizeof *LISTS; index++) {
        check_text(or_unset(cJSON_GetStringValue(cJSON_GetArrayItem(member(paths, LISTS[index]), 0))), kept, LISTS[index]);
    }
    check_text(or_unset(json_text(cJSON_GetArrayItem(member(paths, "ask"), 1), "path")), kept, "an entry to ask for");
    check_text(or_unset(json_text(cJSON_GetArrayItem(member(member(sandbox, "credentials"), "files"), 0), "path")), kept, "a credential");
    forget(&came);
    CHECK(remove(PROJECT "/of [mine]/given.json") == 0);
}

/** Claude Code keeps JSON in a file of its temporary folder and reads such a path from there. */
static void rules_of_json_mean_what_they_did(void) {
    static const char GIVEN[] = "{\"permissions\": {\"deny\": [\"Read(/secret/**)\"]}}";
    static const char *const NAMED[] = {"{\"CLAUDE_CODE_TMPDIR\": \"" ROOT "/named\", \"TEMP\": \"" ROOT "/other\", \"TMPDIR\": \"" ROOT "/other\"}",
                                        "{\"TEMP\": \"" ROOT "/named\", \"TMPDIR\": \"" ROOT "/named\", \"TMP\": \"" ROOT "/other\"}"};
    char own[64];
    char folder[512];
    char expected[1024];
    snprintf(own, sizeof own, OWN_FOLDER, USER_NUMBER);
    for (size_t index = 0; index < sizeof NAMED / sizeof *NAMED; index++) {
        write_as_rule(folder, IS_MAC && index == 1 ? "/tmp" : ROOT "/named", own);
        snprintf(expected, sizeof expected, "Read(/%s/secret/**)", folder);
        outcome came = start(&(launch){.variables = NAMED[index], .arguments = {"--settings", GIVEN}});
        check_text(or_unset(cJSON_GetStringValue(cJSON_GetArrayItem(member(member(came.settings, "permissions"), "deny"), 0))), expected,
                   NAMED[index]);
        forget(&came);
    }
}

static void one_that_may_be_a_value_is_refused(void) {
    static const launch UNSURE[] = {{.arguments = {"--of-tomorrow", "--settings", "{}"}},
                                    {.arguments = {"--of-tomorrow", "--settings={}"}},
                                    {.arguments = {"--of-tomorrow", "--model", "x", "--settings", "{}"}}};
    for (size_t index = 0; index < sizeof UNSURE / sizeof *UNSURE; index++) {
        outcome came = start(&UNSURE[index]);
        CHECK(came.settings == NULL);
        check_text(or_unset(json_text(came.refusal, "message")), "a --settings stands behind an option cc does not know, and whether it is "
                   "that option's value cannot be told, so nothing was started", "unsure");
        forget(&came);
    }
    outcome came = start(&(launch){.arguments = {"--settings", "{}", "--of-tomorrow", "--verbose"}});
    CHECK(came.settings != NULL);
    forget(&came);
}

static void expect_arguments(const launch *given, const char *expected) {
    size_t count = 0;
    while (count < MOST_ARGUMENTS && given->arguments[count] != NULL) {
        count++;
    }
    cJSON *handed = arguments_with_settings(given->arguments, count, "ours");
    char *text = cJSON_PrintUnformatted(handed);
    check_text(text, expected, expected);
    cJSON_free(text);
    cJSON_Delete(handed);
}

static void ours_stands_first_and_alone(void) {
    expect_arguments(&(launch){0}, "[\"--settings\",\"ours\"]");
    expect_arguments(&(launch){.arguments = {"--settings", "a", "-p", "hi"}}, "[\"--settings\",\"ours\",\"-p\",\"hi\"]");
    expect_arguments(&(launch){.arguments = {"-p", "--settings=a", "--settings", "b"}}, "[\"--settings\",\"ours\",\"-p\"]");
    expect_arguments(&(launch){.arguments = {"--model", "--settings", "a"}}, "[\"--settings\",\"ours\",\"--model\",\"--settings\",\"a\"]");
    expect_arguments(&(launch){.arguments = {"-p", "--", "--settings", "a"}}, "[\"--settings\",\"ours\",\"-p\",\"--\",\"--settings\",\"a\"]");
    expect_arguments(&(launch){.arguments = {"--model", "--", "--settings", "a"}}, "[\"--settings\",\"ours\",\"--model\",\"--\"]");
    expect_arguments(&(launch){.arguments = {"mcp", "serve"}}, "[\"--settings\",\"ours\",\"mcp\",\"serve\"]");
}

/** Claude Code refuses one in front of these words, or takes the word for a prompt. */
static void ours_stands_behind_the_word_of_remote_control(void) {
    static const char *const WORDS[] = {"remote-control", "rc", "remote", "sync", "bridge"};
    char expected[256];
    for (size_t index = 0; index < sizeof WORDS / sizeof *WORDS; index++) {
        snprintf(expected, sizeof expected, "[\"%s\",\"--settings\",\"ours\",\"--spawn\",\"worktree\"]", WORDS[index]);
        expect_arguments(&(launch){.arguments = {WORDS[index], "--spawn", "worktree", "--settings", "a"}}, expected);
    }
    expect_arguments(&(launch){.arguments = {"-p", "rc"}}, "[\"--settings\",\"ours\",\"-p\",\"rc\"]");
}

/** Handed the placeholder Claude Code takes no model, proxy and header from its settings, so it gets them as variables. */
static void what_claude_code_no_longer_takes_from_its_settings_is_carried(const char *of_project) {
    static const char *const CARRIED[] = {"ANTHROPIC_MODEL", "ANTHROPIC_DEFAULT_SONNET_MODEL", "ANTHROPIC_SMALL_FAST_MODEL",
                                          "CLAUDE_CODE_SUBAGENT_MODEL", "HTTPS_PROXY"};
    static const char *const LEFT[] = {"ANTHROPIC_PROFILE", "ANTHROPIC_CONFIG_DIR", "ANTHROPIC_FEDERATION_RULE_ID", "NO_PROXY_OF_MINE"};
    char settings[256];
    char project[256];
    for (size_t index = 0; index < sizeof CARRIED / sizeof *CARRIED; index++) {
        int is_proxy = strcmp(CARRIED[index], "HTTPS_PROXY") == 0;
        snprintf(settings, sizeof settings, "{\"env\": {\"%s\": \"of-the-settings\"}}", CARRIED[index]);
        snprintf(project, sizeof project, "{\"%s\": \"of-the-user\"}", CARRIED[index]);
        expect_variable(&(launch){.variables = project, .arguments = {"--settings", settings}}, CARRIED[index], "of-the-settings", "given");
        write_text(of_project, settings);
        expect_variable(&(launch){.variables = project}, CARRIED[index], is_proxy ? "of-the-user" : "of-the-settings", "of the project");
        outcome came = start(&(launch){0});
        const char *line = cJSON_GetStringValue(cJSON_GetArrayItem(came.lines, 0));
        CHECK(is_proxy ? line != NULL && strstr(line, " does not count in cc, what holds instead: no proxy") != NULL : line == NULL);
        forget(&came);
        (void)remove(of_project);
    }
    for (size_t index = 0; index < sizeof LEFT / sizeof *LEFT; index++) {
        snprintf(settings, sizeof settings, "{\"env\": {\"%s\": \"of-the-project\"}}", LEFT[index]);
        write_text(of_project, settings);
        expect_variable(&(launch){0}, LEFT[index], "unset", "a login of the project's");
        (void)remove(of_project);
    }
    expect_variable(&(launch){.arguments = {"--settings", "{\"env\": {\"MINE\": \"a\"}}"}}, "MINE", "unset", "what it still takes");
}

static void only_the_placeholder_takes_the_settings_say(void) {
    expect_variable(&(launch){0}, HOST, "1", "with the placeholder");
    expect_variable(&(launch){.variables = "{" LOGIN "}"}, HOST, "unset", "with a login");
    expect_variable(&(launch){.variables = "{" LOGIN ", \"" HOST "\": \"1\"}"}, HOST, "", "with a login, inside a launch without");
    expect_variable(&(launch){.variables = "{" LOGIN "}", .arguments = {"--settings", "{\"env\": {\"ANTHROPIC_API_KEY\": \"\"}}"}},
                    "ANTHROPIC_API_KEY", "", "a key the settings take away");
}

static void a_hook_that_starts_claude_is_told(void) {
    static const struct {
        const char *command;
        int is_told;
    } CASES[] = {{"claude -p hi", 1},          {"echo a | claude -p", 1},   {"x && claude", 1},        {"cc -p hi", 0},
                 {"~/.claude/hooks/a.sh", 0}, {"claude-notify", 0},        {"node claude.js", 0},     {"(claude)", 1}};
    for (size_t index = 0; index < sizeof CASES / sizeof *CASES; index++) {
        char settings[256];
        snprintf(settings, sizeof settings, "{\"hooks\": {\"Stop\": [{\"hooks\": [{\"type\": \"command\", \"command\": \"%s\"}]}]}}",
                 CASES[index].command);
        outcome came = start(&(launch){.arguments = {"--settings", settings}});
        CHECK(cJSON_GetArraySize(came.lines) == CASES[index].is_told);
        forget(&came);
        came = start(&(launch){.variables = "{" LOGIN "}", .arguments = {"--settings", settings}});
        CHECK(cJSON_GetArraySize(came.lines) == 0);
        forget(&came);
    }
}

int main(void) {
    (void)remove(PROJECT "/.claude/settings.json");
    CHECK(spisor_make_directories(PROJECT) == SPISOR_OK);
    whom_claude_code_asks_is_settled();
    what_the_user_gives_is_kept_but_for_that();
    every_spelling_of_a_variable_is_replaced_where_it_is_one();
    rules_for_a_path_are_written_out();
    one_that_may_be_a_value_is_refused();
    rules_of_json_mean_what_they_did();
    paths_of_the_sandbox_are_written_out();
    ours_stands_first_and_alone();
    ours_stands_behind_the_word_of_remote_control();
    what_claude_code_no_longer_takes_from_its_settings_is_carried(PROJECT "/.claude/settings.json");
    what_claude_code_no_longer_takes_from_its_settings_is_carried(PROJECT "/.claude/settings.local.json");
    only_the_placeholder_takes_the_settings_say();
    a_hook_that_starts_claude_is_told();
    return check_summary("session_settings_test");
}
