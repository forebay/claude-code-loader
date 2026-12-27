#include <stdio.h>
#include <string.h>

#include "check.h"
#include "environment/environment.h"
#include "environment/managed_settings.h"
#include "held_file.h"
#include "program/environment.h"
#include "spisor/allocation.h"
#include "spisor/file.h"
#include "spisor/path.h"
#include "system.h"
#include "text.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

/**
 * @file
 * What an organization manages and what `--settings` brings counts as the settings files do: an address in it is refused
 * by the same words, and a login in it is Claude Code's own. The organization's place is one of the test's, and its
 * registry a hive in a file of the test's.
 */

#if defined(_WIN32)
#define REMOVE_FOLDER(path) (RemoveDirectoryA(path) ? 0 : -1)
#else
#include <unistd.h>
#define REMOVE_FOLDER(path) rmdir(path)
#endif

#define ROOT SCRATCH_PATH "/settings-layers"
#define USER ROOT "/user"
#define PROJECT ROOT "/project"
#define MANAGED ROOT "/managed"
#define DOOR "http://127.0.0.1:40001"
#define PLACEHOLDER "sk-placeholder"
#define GATEWAY "{\"env\": {\"ANTHROPIC_BASE_URL\": \"https://gateway.example/hidden\"}}"
#define TOKEN(token) "{\"env\": {\"ANTHROPIC_AUTH_TOKEN\": \"" token "\"}}"
#define HELPER(helper) "{\"apiKeyHelper\": " helper "}"
#define EMPTIED_BESIDE(variable) "{\"env\": {\"ANTHROPIC_AUTH_TOKEN\": \"\", \"" variable "\": \"mine\"}}"
#define TOKENS "{\"claudeAiOauth\": {\"accessToken\": \"invented\", \"refreshToken\": \"invented\"}}"
#define LOGIN_TOKEN "{\"env\": {\"CLAUDE_CODE_OAUTH_TOKEN\": \"mine\"}}"
#define NAMED_FILE "the file named by --settings"
#define MOST_ARGUMENTS 6

typedef struct settings_place {
    const char *path;
    const char *text;
} settings_place;

/** One launch: what lies in files, what follows `cc`, and the variables it has beside its home. */
typedef struct launch {
    settings_place files[4];
    const char *arguments[MOST_ARGUMENTS];
    const char *variables;
    managed_registry_key machine_key;
    managed_registry_key user_key;
} launch;

static void write_text(const char *path, const char *text) {
    char folder[512];
    snprintf(folder, sizeof folder, "%s", path);
    *strrchr(folder, '/') = '\0';
    CHECK(spisor_make_directories(folder) == SPISOR_OK);
    CHECK(spisor_replace_file(path, (const uint8_t *)text, strlen(text)) == SPISOR_OK);
}

static cJSON *variables_of(const launch *given) {
    cJSON *variables = cJSON_Parse(given->variables == NULL ? "{}" : given->variables);
    cJSON_AddStringToObject(variables, IS_WINDOWS ? "USERPROFILE" : "HOME", USER);
    return variables;
}

static size_t count_arguments(const launch *given) {
    size_t count = 0;
    while (count < MOST_ARGUMENTS && given->arguments[count] != NULL) {
        count++;
    }
    return count;
}

/**
 * What Claude Code is started with, freed; NULL with *refusal set when nothing is started. *lines, freed as well, is what
 * the user is told either way.
 */
static cJSON *start_telling(const launch *given, cJSON **lines, cJSON **refusal) {
    cJSON *variables = variables_of(given);
    claude_models models;
    claude_session session = {.environment = variables,
                              .folder = PROJECT,
                              .arguments = given->arguments,
                              .argument_count = count_arguments(given),
                              .managed = {MANAGED, given->machine_key, given->user_key},
                              .loader_id = "claude-code-loader",
                              .door = {DOOR, "Bearer " PLACEHOLDER},
                              .address = DOOR,
                              .upstream = "https://models.example",
                              .cache = ROOT "/cache"};
    for (size_t index = 0; index < 4 && given->files[index].path != NULL; index++) {
        write_text(given->files[index].path, given->files[index].text);
    }
    cJSON *started = claude_environment(&session, &models, refusal);
    CHECK((started == NULL) == (*refusal != NULL));
    for (size_t index = 0; index < 4 && given->files[index].path != NULL; index++) {
        CHECK(remove(given->files[index].path) == 0);
    }
    *lines = cJSON_Duplicate(models.lines, 1);
    claude_models_end(&models);
    cJSON_Delete(variables);
    return started;
}

static cJSON *start(const launch *given, cJSON **refusal) {
    cJSON *lines;
    cJSON *started = start_telling(given, &lines, refusal);
    cJSON_Delete(lines);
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

static void expect_started(const launch *given, const char *label) {
    expect(given, NULL, NULL, label);
}

/** Expects the launch to be refused for the gateway in what is called name. */
static void expect_gateway(const launch *given, const char *name) {
    char message[1024];
    char fix[1024];
    snprintf(message, sizeof message, "%s sets ANTHROPIC_BASE_URL to https://gateway.example:443 and a path, which Claude Code "
             "goes by and so past claude-code-proxy, so nothing was started", name);
    snprintf(fix, sizeof fix, "take ANTHROPIC_BASE_URL out of the env in %s, and to go on using that address set the setting "
             "upstream of claude-code-proxy to it", name);
    expect(given, message, fix, name);
}

#define PAST ", and Claude Code may still find an address in it and go past claude-code-proxy, so nothing was started"
#define UNSURE " cannot be read" PAST

/** Expects the launch to be refused for what is called name, which is no JSON. */
static void expect_invalid(const launch *given, const char *name) {
    char message[1024];
    snprintf(message, sizeof message, "%s" UNSURE, name);
    expect(given, message, "it is not valid JSON; Claude Code's own start message or a JSON checker shows the place", name);
}

#define ASK "ask whoever manages this computer"

/** Expects words for somebody who can change nothing of it. */
static void expect_managed_address(const launch *given, const char *label) {
    expect(given, "Your organization sets the address Claude Code uses, so cc cannot be used here",
           "start Claude Code with `claude`, or " ASK, label);
}

static void expect_managed_invalid(const launch *given, const char *name) {
    char message[1024];
    snprintf(message, sizeof message, "Your organization manages Claude Code here, and %s is not valid JSON" PAST,
             name);
    expect(given, message, ASK, name);
    cJSON *refusal = NULL;
    cJSON_Delete(start(given, &refusal));
    CHECK(cJSON_IsTrue(member(refusal, "isManaged")));
    cJSON_Delete(refusal);
}

/** path as the user is told it. */
static const char *native(const char *path) {
    static char text[512];
    const char *segments[2] = {path, "."};
    char *joined = spisor_path_join(IS_WINDOWS, segments, 2);
    snprintf(text, sizeof text, "%s", joined);
    spisor_memory_release(joined);
    return text;
}

/** Expects the launch to be handed the placeholder, or not to be. */
static void expect_placeholder(const launch *given, int is_handed, const char *label) {
    cJSON *refusal = NULL;
    cJSON *started = start(given, &refusal);
    const char *token = spisor_program_variable(started, "ANTHROPIC_AUTH_TOKEN");
    int is_placeholder = token != NULL && strcmp(token, PLACEHOLDER) == 0;
    check_text(refusal != NULL ? json_text(refusal, "message") : is_placeholder ? "handed" : "kept out",
               is_handed ? "handed" : "kept out", label);
    cJSON_Delete(refusal);
    cJSON_Delete(started);
}

static void an_address_an_organization_manages_is_refused(void) {
    static const char *const FILES[] = {MANAGED "/managed-settings.json", MANAGED "/managed-settings.d/10-gateway.json"};
    for (size_t index = 0; index < sizeof FILES / sizeof *FILES; index++) {
        expect_managed_address(&(launch){.files = {{FILES[index], GATEWAY}}}, FILES[index]);
        expect_managed_invalid(&(launch){.files = {{FILES[index], "{ broken"}}}, native(FILES[index]));
        expect_started(&(launch){.files = {{FILES[index], "{\"env\": {\"OTHER\": \"x\"}}"}}}, FILES[index]);
    }
}

static void what_claude_code_does_not_read_beside_the_managed_files_is_not_read(void) {
    static const char *const FILES[] = {MANAGED "/managed-settings.d/.hidden.json", MANAGED "/managed-settings.d/a.JSON",
                                        MANAGED "/managed-settings.d/a.txt", MANAGED "/managed-settings.d/in/a.json",
                                        MANAGED "/other.json"};
    for (size_t index = 0; index < sizeof FILES / sizeof *FILES; index++) {
        expect_started(&(launch){.files = {{FILES[index], GATEWAY}}}, FILES[index]);
    }
}

static void an_address_in_the_settings_argument_is_refused(void) {
    const char *named = "the --settings argument";
    settings_place file = {PROJECT "/extra.json", GATEWAY};
    expect_gateway(&(launch){.arguments = {"--settings", GATEWAY}}, named);
    expect_gateway(&(launch){.arguments = {"--settings=" GATEWAY}}, named);
    expect_gateway(&(launch){.arguments = {"--settings", " \n" GATEWAY " "}}, named);
    expect_gateway(&(launch){.arguments = {"-p", "hello", "--settings", GATEWAY, "--verbose"}}, named);
    expect_gateway(&(launch){.files = {file}, .arguments = {"--settings", "extra.json"}}, NAMED_FILE);
    expect_gateway(&(launch){.files = {file}, .arguments = {"--settings=./extra.json"}}, NAMED_FILE);
    expect_gateway(&(launch){.files = {file}, .arguments = {"--settings", PROJECT "/extra.json"}}, NAMED_FILE);
    file.text = "{ broken";
    expect_invalid(&(launch){.files = {file}, .arguments = {"--settings", "extra.json"}}, NAMED_FILE);
    expect_invalid(&(launch){.arguments = {"--settings", "{\"env\": {},}"}}, named);
}

static void only_the_last_settings_argument_before_the_words_of_a_prompt_counts(void) {
    expect_started(&(launch){.arguments = {"--settings", GATEWAY, "--settings", "{}"}}, "one before the last");
    expect_started(&(launch){.arguments = {"--settings", "{\"env\": {},}", "--settings", "{}"}}, "a broken one before the last");
    expect_gateway(&(launch){.arguments = {"--settings", "{}", "--settings", GATEWAY}}, "the --settings argument");
    expect_placeholder(&(launch){.arguments = {"--settings", TOKEN("mine"), "--", "--settings", "{}"}}, 0, "nothing behind --");
    expect_placeholder(&(launch){.arguments = {"--", "--settings", TOKEN("mine")}}, 1, "a login behind --");
    expect_started(&(launch){.arguments = {"--", "--settings", "{\"env\": {},}"}}, "a broken one behind --");
}

/** The word behind an option that takes a value is that value, whatever it looks like. */
static void a_value_of_another_option_is_no_option(void) {
    static const char *const VALUED[] = {"--append-system-prompt", "--system-prompt", "--model", "--add-dir", "-n",
                                         "--max-turns", "--append-system-prompt-file"};
    const char *argument = "the --settings argument";
    settings_place users = {USER "/.claude/settings.json", GATEWAY};
    for (size_t index = 0; index < sizeof VALUED / sizeof *VALUED; index++) {
        const char *option = VALUED[index];
        expect_gateway(&(launch){.arguments = {"--settings", GATEWAY, option, "--settings", "hello"}}, argument);
        expect_started(&(launch){.arguments = {option, "--settings", GATEWAY}}, option);
        expect_started(&(launch){.arguments = {option, "--settings=" GATEWAY}}, option);
        expect_gateway(&(launch){.files = {users}, .arguments = {option, "--setting-sources=project"}}, native(users.path));
        expect_gateway(&(launch){.arguments = {option, "--", "--settings", GATEWAY}}, argument);
        expect_gateway(&(launch){.arguments = {option, "x", "--settings", GATEWAY}}, argument);
    }
}

/** `-d` and `--resume` take a word only when it is no option, `-pn` and `-nname` none, and neither does one with a `=`. */
static void an_option_that_takes_no_other_leaves_it_one(void) {
    static const char *const OTHERS[] = {"-p", "--verbose", "--continue", "-d", "--resume", "--model=opus", "-pn", "-nname", "-"};
    settings_place users = {USER "/.claude/settings.json", GATEWAY};
    for (size_t index = 0; index < sizeof OTHERS / sizeof *OTHERS; index++) {
        const char *option = OTHERS[index];
        expect_gateway(&(launch){.arguments = {option, "--settings", GATEWAY}}, "the --settings argument");
        expect_started(&(launch){.arguments = {"--settings", GATEWAY, option, "--settings", "{}"}}, option);
        expect_started(&(launch){.files = {users}, .arguments = {option, "--setting-sources", "project"}}, option);
    }
}

/** An option of another version may take the next word or not, so an address either way is refused. */
static void behind_an_option_nobody_knows_an_address_is_refused_either_way(void) {
    const char *message = "a --settings beside an option cc does not know sets ANTHROPIC_BASE_URL to https://gateway.example:443 "
                          "and a path, and whether Claude Code goes by it cannot be told, so nothing was started";
    const char *fix = "take ANTHROPIC_BASE_URL out of every --settings, or leave the option cc does not know out";
    settings_place users = {USER "/.claude/settings.json", GATEWAY};
    expect_gateway(&(launch){.arguments = {"--of-tomorrow", "--settings", GATEWAY}}, "the --settings argument");
    expect(&(launch){.arguments = {"--settings", GATEWAY, "--of-tomorrow", "--settings", "hello"}}, message, fix, "one before");
    expect(&(launch){.arguments = {"--of-tomorrow", "--settings", "--settings", GATEWAY}}, message, fix, "one after");
    expect(&(launch){.arguments = {"--of-tomorrow", "--model", "--settings", GATEWAY}}, message, fix, "one that takes a value between");
    expect_gateway(&(launch){.files = {users}, .arguments = {"--of-tomorrow", "--setting-sources", "project"}}, native(users.path));
    expect_started(&(launch){.arguments = {"--settings", GATEWAY, "--of-tomorrow", "word", "--settings", "{}"}}, "a word between");
    expect_started(&(launch){.arguments = {"--settings", GATEWAY, "--of-tomorrow=x", "--settings", "{}"}}, "its value in it");
    expect_started(&(launch){.arguments = {"--of-tomorrow", "--settings", "{\"env\": {}}"}}, "no address");
}

/** Whether `--` ends the options or is the value of the one before it depends on every option Claude Code has. */
static void an_address_behind_the_end_of_the_options_is_refused_as_what_it_may_be(void) {
    const char *message = "a --settings behind -- sets ANTHROPIC_BASE_URL to https://gateway.example:443 and a path, and whether "
                          "Claude Code goes by it or takes it for a word of the prompt cannot be told, so nothing was started";
    const char *fix = "put --settings before -- and take ANTHROPIC_BASE_URL out of it, or leave it out of the prompt";
    expect(&(launch){.arguments = {"--of-tomorrow", "--", "--settings", GATEWAY}}, message, fix, "a value");
    expect(&(launch){.arguments = {"--settings", "{}", "--", "--settings=" GATEWAY}}, message, fix, "a word");
}

/** A key can stand in what was meant to be JSON and is taken for the name of a file. */
static void a_settings_argument_that_is_no_file_is_never_shown(void) {
    static const char *const MEANT_AS_JSON[] = {"\"env\":{\"ANTHROPIC_API_KEY\":\"sk-secret\"}",
                                                "{\"env\":{\"ANTHROPIC_API_KEY\":\"sk-secret\"}",
                                                "--settings={\"env\":{\"ANTHROPIC_API_KEY\":\"sk-secret\"}}", "sk-secret"};
    for (size_t index = 0; index < sizeof MEANT_AS_JSON / sizeof *MEANT_AS_JSON; index++) {
        cJSON *refusal = NULL;
        cJSON *started = start(&(launch){.arguments = {"--settings", MEANT_AS_JSON[index]}}, &refusal);
        char *said = cJSON_PrintUnformatted(refusal);
        CHECK(said == NULL || (strstr(said, "secret") == NULL && strstr(said, "ANTHROPIC") == NULL && strstr(said, "env") == NULL));
        CHECK(said == NULL || strstr(said, "--settings") != NULL);
        cJSON_free(said);
        cJSON_Delete(refusal);
        cJSON_Delete(started);
    }
}

/** Claude Code takes it for the name of a file and starts nothing; on Windows no file can even be looked for by it. */
static void a_settings_argument_with_half_a_json_is_a_file_that_is_not_there(void) {
    launch given = {.arguments = {"--settings", "{\"env\":"}};
    if (IS_WINDOWS) {
        expect(&given, NAMED_FILE UNSURE, "hand --settings the name of a file you may read or whole JSON, or leave it out", "half a JSON");
    } else {
        expect_started(&given, "half a JSON");
    }
}

/** What Claude Code cannot find it says itself. */
static void a_settings_argument_that_sets_no_address_starts(void) {
    expect_started(&(launch){.arguments = {"--settings", "{\"model\": \"opus\"}"}}, "no address");
    expect_started(&(launch){.arguments = {"--settings", "none.json"}}, "no file");
    expect_started(&(launch){.arguments = {"--settings", ""}}, "nothing");
    expect_started(&(launch){.arguments = {"--settings"}}, "no value");
    expect_started(&(launch){.arguments = {"--settings-of-another", GATEWAY}}, "another argument");
    expect_started(&(launch){.arguments = {"-p", GATEWAY}}, "a prompt");
}

static void a_login_in_any_settings_keeps_the_placeholder_out(void) {
    static const char *const FILES[] = {USER "/.claude/settings.json", PROJECT "/.claude/settings.json",
                                        PROJECT "/.claude/settings.local.json", MANAGED "/managed-settings.json",
                                        MANAGED "/managed-settings.d/a.json"};
    static const char *const LOGINS[] = {TOKEN("mine"), "{\"env\": {\"ANTHROPIC_AUTH_TOKEN\": 123}}",
                                         "{\"env\": {\"ANTHROPIC_API_KEY\": \"mine\"}}"};
    expect_placeholder(&(launch){0}, 1, "no login");
    for (size_t login = 0; login < sizeof LOGINS / sizeof *LOGINS; login++) {
        for (size_t index = 0; index < sizeof FILES / sizeof *FILES; index++) {
            expect_placeholder(&(launch){.files = {{FILES[index], LOGINS[login]}}}, 0, FILES[index]);
        }
        expect_placeholder(&(launch){.arguments = {"--settings", LOGINS[login]}}, 0, "the argument");
    }
    expect_placeholder(&(launch){.files = {{FILES[0], TOKEN(PLACEHOLDER)}}}, 1, "the placeholder itself");
    expect_placeholder(&(launch){.files = {{FILES[0], "{\"ANTHROPIC_API_KEY\": \"mine\"}"}}}, 1, "beside the env");
    expect_placeholder(&(launch){.files = {{FILES[0], "{\"env\": {\"ANTHROPIC_API_KEY\": {}}}"}}}, 1, "no text");
}

/** @implNote Measured with Claude Code 2.1.358 for the project's `settings.json`; its `settings.local.json` was not. */
static void a_login_token_of_the_project_is_nobodys(void) {
    static const char *const PROJECTS[] = {PROJECT "/.claude/settings.json", PROJECT "/.claude/settings.local.json"};
    static const char *const OTHERS[] = {USER "/.claude/settings.json", MANAGED "/managed-settings.json"};
    for (size_t index = 0; index < 2; index++) {
        const char *variables = "{\"CLAUDE_CODE_OAUTH_TOKEN\": \"mine\"}";
        const char *emptied = "{\"env\": {\"CLAUDE_CODE_OAUTH_TOKEN\": \"\"}}";
        expect_placeholder(&(launch){.files = {{PROJECTS[index], LOGIN_TOKEN}}}, 1, PROJECTS[index]);
        expect_placeholder(&(launch){.files = {{PROJECTS[index], emptied}}, .variables = variables}, 0, "one the project empties");
        expect_placeholder(&(launch){.files = {{OTHERS[index], LOGIN_TOKEN}}}, 0, OTHERS[index]);
    }
    expect_placeholder(&(launch){.arguments = {"--settings", LOGIN_TOKEN}}, 0, "the argument");
}

/** Expects the launch to start on the placeholder, which Claude Code then takes from its variables alone. */
static void expect_emptied(const launch *given, const char *label) {
    cJSON *refusal = NULL;
    cJSON *started = start(given, &refusal);
    const char *token = spisor_program_variable(started, "ANTHROPIC_AUTH_TOKEN");
    const char *host = spisor_program_variable(started, "CLAUDE_CODE_PROVIDER_MANAGED_BY_HOST");
    check_text(token == NULL ? "none" : token, PLACEHOLDER, label);
    check_text(host == NULL ? "unset" : host, "1", label);
    cJSON_Delete(refusal);
    cJSON_Delete(started);
}

static void expect_managed_emptied(const launch *given, const char *label) {
    expect(given, "Your organization empties ANTHROPIC_AUTH_TOKEN, and Claude Code has no login of its own, so cc cannot be used here",
           "sign in to Claude Code itself with `claude`, or " ASK, label);
}

/** Expects the launch to start on the other login there is, the user being told that name empties the token. */
static void expect_told_of_emptied(const launch *given, const char *name, const char *label) {
    char line[1024];
    cJSON *refusal = NULL;
    cJSON *lines = NULL;
    cJSON *started = start_telling(given, &lines, &refusal);
    snprintf(line, sizeof line, "%s empties ANTHROPIC_AUTH_TOKEN, so Claude Code goes by another login it has", name);
    CHECK(refusal == NULL && spisor_program_variable(started, "ANTHROPIC_AUTH_TOKEN") == NULL);
    check_text(cJSON_GetStringValue(cJSON_GetArrayItem(lines, 0)), line, label);
    CHECK(cJSON_GetArraySize(lines) == 1);
    cJSON_Delete(refusal);
    cJSON_Delete(lines);
    cJSON_Delete(started);
}

static void a_token_the_settings_empty_is_told_or_not_missed(void) {
    const char *user = USER "/.claude/settings.json";
    const char *shared = PROJECT "/.claude/settings.json";
    const char *argument = "the --settings argument";
    char name[1024];
    snprintf(name, sizeof name, "%s", native(user));
    expect_emptied(&(launch){.files = {{user, TOKEN("")}}}, "empty");
    expect_emptied(&(launch){.files = {{user, TOKEN("  ")}}}, "blank");
    expect_emptied(&(launch){.files = {{user, TOKEN("")}}, .variables = "{\"ANTHROPIC_AUTH_TOKEN\": \"mine\"}"}, "a token");
    expect_emptied(&(launch){.arguments = {"--settings", TOKEN("")}}, "the argument");
    expect_emptied(&(launch){.files = {{user, TOKEN("")}, {shared, HELPER("\"\"")}}}, "an emptied helper");
    expect_told_of_emptied(&(launch){.files = {{user, EMPTIED_BESIDE("ANTHROPIC_API_KEY")}}}, name, "a key in the settings");
    expect_told_of_emptied(&(launch){.files = {{user, EMPTIED_BESIDE("CLAUDE_CODE_OAUTH_TOKEN")}}}, name, "a login token");
    expect_told_of_emptied(&(launch){.files = {{user, TOKEN("")}, {shared, HELPER("\"none\"")}}}, name, "a helper");
    expect_told_of_emptied(&(launch){.files = {{user, TOKEN("")}, {USER "/.claude/.credentials.json", TOKENS}}}, name, "a Claude login");
    expect_told_of_emptied(&(launch){.arguments = {"--settings", TOKEN("")}, .variables = "{\"ANTHROPIC_API_KEY\": \"mine\"}"},
                           argument, "a key in the environment");
}

static void what_an_organization_empties_is_told_as_its_doing(void) {
    launch given = {.files = {{MANAGED "/managed-settings.json", TOKEN("")}}, .variables = "{\"ANTHROPIC_API_KEY\": \"mine\"}"};
    expect_told_of_emptied(&given, "Your organization", "a managed file");
}

/** Which files count is what the argument names, for an address, for a login and for one that is broken. */
static void setting_sources_decides_which_files_count(void) {
    static const char *const FILES[] = {USER "/.claude/settings.json", PROJECT "/.claude/settings.json",
                                        PROJECT "/.claude/settings.local.json"};
    static const struct {
        const char *sources;
        int reads[3];
    } CASES[] = {{"user", {1, 0, 0}},         {"project", {0, 1, 0}}, {"local", {0, 0, 1}}, {"", {0, 0, 0}},
                 {" user , local", {1, 0, 1}}, {"project,project", {0, 1, 0}}};
    for (size_t index = 0; index < sizeof CASES / sizeof *CASES; index++) {
        for (size_t file = 0; file < 3; file++) {
            const char *sources = CASES[index].sources;
            launch address = {.files = {{FILES[file], GATEWAY}}, .arguments = {"--setting-sources", sources}};
            launch login = {.files = {{FILES[file], TOKEN("mine")}}, .arguments = {"--setting-sources", sources}};
            launch broken = {.files = {{FILES[file], "{ broken"}}, .arguments = {"--setting-sources", sources}};
            if (CASES[index].reads[file]) {
                expect_gateway(&address, native(FILES[file]));
                expect_invalid(&broken, native(FILES[file]));
            } else {
                expect_started(&address, sources);
                expect_started(&broken, sources);
            }
            expect_placeholder(&login, !CASES[index].reads[file], sources);
        }
    }
    settings_place user = {FILES[0], GATEWAY};
    expect_started(&(launch){.files = {user}, .arguments = {"--setting-sources=project"}}, "in one word");
    expect_started(&(launch){.files = {user}, .arguments = {"--setting-sources", "user", "--setting-sources", "local"}}, "the last");
    expect_gateway(&(launch){.files = {user}, .arguments = {"--", "--setting-sources", "local"}}, native(FILES[0]));
    expect_managed_address(&(launch){.files = {{MANAGED "/managed-settings.json", GATEWAY}}, .arguments = {"--setting-sources", ""}},
                           "what an organization manages always counts");
    expect_gateway(&(launch){.arguments = {"--setting-sources", "", "--settings", GATEWAY}}, "the --settings argument");
}

/** Restricted, Claude Code goes by `--settings` and by what an organization manages, and by none of the three files. */
static void restricted_mode_leaves_the_files_out(void) {
    static const char *const FILES[] = {USER "/.claude/settings.json", PROJECT "/.claude/settings.json",
                                        PROJECT "/.claude/settings.local.json"};
    for (size_t file = 0; file < 3; file++) {
        settings_place address = {FILES[file], GATEWAY};
        expect_started(&(launch){.files = {address}, .arguments = {"--restricted"}}, FILES[file]);
        expect_started(&(launch){.files = {address}, .arguments = {"--setting-sources", "user,project,local", "--restricted"}},
                       "whichever files are asked for before it");
        expect_started(&(launch){.files = {address}, .arguments = {"--restricted", "--setting-sources=user,project,local"}},
                       "or after it");
        expect_started(&(launch){.files = {{FILES[file], "{ broken"}}, .arguments = {"--restricted"}}, "a broken file");
        expect_placeholder(&(launch){.files = {{FILES[file], TOKEN("mine")}}, .arguments = {"--restricted"}}, 1, "a login in it");
        expect_placeholder(&(launch){.files = {{FILES[file], TOKEN("")}}, .arguments = {"--restricted"}}, 1, "an emptied token");
        expect_gateway(&(launch){.files = {address}, .arguments = {"--", "--restricted"}}, native(FILES[file]));
        expect_gateway(&(launch){.files = {address}, .arguments = {"--append-system-prompt", "--restricted"}}, native(FILES[file]));
        expect_gateway(&(launch){.files = {address}, .arguments = {"--of-tomorrow", "--restricted"}}, native(FILES[file]));
    }
    expect_gateway(&(launch){.arguments = {"--restricted", "--settings", GATEWAY}}, "the --settings argument");
    expect_managed_address(&(launch){.files = {{MANAGED "/managed-settings.json", GATEWAY}}, .arguments = {"--restricted"}},
                           "what an organization manages, restricted");
}

/** In bare mode Claude Code goes by a key, a token and the helper of `--settings`, and reads the files as ever. */
static void bare_mode_goes_by_fewer_logins(void) {
    const char *user = USER "/.claude/settings.json";
    const char *helper = HELPER("\"none\"");
    settings_place account = {USER "/.claude/.credentials.json", TOKENS};
    expect_placeholder(&(launch){.files = {account}}, 0, "an account");
    expect_placeholder(&(launch){.files = {account}, .arguments = {"--bare"}}, 1, "an account, bare");
    expect_placeholder(&(launch){.files = {account}, .arguments = {"--", "--bare"}}, 0, "an account, bare a word");
    expect_placeholder(&(launch){.files = {account}, .arguments = {"--append-system-prompt", "--bare"}}, 1, "bare the value of another");
    expect_placeholder(&(launch){.files = {account}, .arguments = {"--append-system-prompt", "--", "--bare"}}, 1, "-- the value of another");
    expect_placeholder(&(launch){.files = {account}, .arguments = {"--append-system-prompt", "x", "--", "--bare"}}, 0, "bare a word of the prompt");
    expect_placeholder(&(launch){.files = {{USER "/.claude.json", "{\"primaryApiKey\": \"k\"}"}}, .arguments = {"--bare"}}, 1, "a stored key");
    expect_placeholder(&(launch){.variables = "{\"CLAUDE_CODE_OAUTH_TOKEN\": \"o\"}", .arguments = {"--bare"}}, 1, "a login token");
    expect_placeholder(&(launch){.variables = "{\"ANTHROPIC_API_KEY\": \"k\"}", .arguments = {"--bare"}}, 0, "a key");
    expect_placeholder(&(launch){.variables = "{\"ANTHROPIC_AUTH_TOKEN\": \"t\"}", .arguments = {"--bare"}}, 0, "a token");
    expect_placeholder(&(launch){.files = {{user, TOKEN("mine")}}, .arguments = {"--bare"}}, 0, "a token in a file");
    expect_placeholder(&(launch){.files = {{user, helper}}, .arguments = {"--bare"}}, 1, "a helper in a file");
    expect_placeholder(&(launch){.files = {{MANAGED "/managed-settings.json", helper}}, .arguments = {"--bare"}}, 1, "a managed helper");
    expect_placeholder(&(launch){.arguments = {"--bare", "--settings", helper}}, 0, "the argument's helper");
    expect_gateway(&(launch){.files = {{user, GATEWAY}}, .arguments = {"--bare"}}, native(user));
    static const struct {
        const char *variables;
        int is_bare;
    } SIMPLE[] = {{"{\"CLAUDE_CODE_SIMPLE\": \"1\"}", 1},     {"{\"CLAUDE_CODE_SIMPLE\": \"true\"}", 1}, {"{\"CLAUDE_CODE_SIMPLE\": \"yes\"}", 1},
                  {"{\"CLAUDE_CODE_SIMPLE\": \"false\"}", 0}, {"{\"CLAUDE_CODE_SIMPLE\": \"0\"}", 0},    {"{\"CLAUDE_CODE_SIMPLE\": \"\"}", 0}};
    for (size_t index = 0; index < sizeof SIMPLE / sizeof *SIMPLE; index++) {
        expect_placeholder(&(launch){.files = {account}, .variables = SIMPLE[index].variables}, SIMPLE[index].is_bare, SIMPLE[index].variables);
    }
    expect_placeholder(&(launch){.files = {account, {user, "{\"env\": {\"CLAUDE_CODE_SIMPLE\": \"1\"}}"}}}, 1, "bare by the settings");
    expect_emptied(&(launch){.files = {account, {user, TOKEN("")}}, .arguments = {"--bare"}}, "emptied in bare mode");
}

static void a_folder_called_as_a_managed_file_is_passed_by(void) {
    settings_place inside = {MANAGED "/managed-settings.d/a.json/x", "x"};
    expect_started(&(launch){.files = {inside}}, "a folder called a.json");
    CHECK(REMOVE_FOLDER(MANAGED "/managed-settings.d/a.json") == 0);
}

/** The helper named is no program, and one that was run would leave its mark. */
static void a_key_helper_is_a_login_and_is_not_run(void) {
    static const char *const RISING[] = {USER "/.claude/settings.json", PROJECT "/.claude/settings.json",
                                         PROJECT "/.claude/settings.local.json", MANAGED "/managed-settings.json",
                                         MANAGED "/managed-settings.d/10.json"};
    const char *helper = HELPER("\"echo ran > \\\"" ROOT "/ran\\\"\"");
    for (size_t index = 0; index < sizeof RISING / sizeof *RISING; index++) {
        expect_placeholder(&(launch){.files = {{RISING[index], helper}}}, 0, RISING[index]);
        expect_placeholder(&(launch){.files = {{RISING[index], HELPER("\"\"")}}}, 1, "an empty helper");
        expect_placeholder(&(launch){.files = {{RISING[index], HELPER("5")}}}, 1, "a helper that is no text");
        if (index > 0) {
            expect_placeholder(&(launch){.files = {{RISING[index - 1], helper}, {RISING[index], HELPER("\"\"")}}}, 1, "taken away");
            expect_placeholder(&(launch){.files = {{RISING[index - 1], helper}, {RISING[index], HELPER("null")}}}, 0, "left alone");
            expect_placeholder(&(launch){.files = {{RISING[index - 1], HELPER("\"\"")}, {RISING[index], helper}}}, 0, "given back");
        }
    }
    expect_placeholder(&(launch){.arguments = {"--settings", helper}}, 0, "the argument");
    expect_placeholder(&(launch){.arguments = {"--settings", helper, "--settings", "{}"}}, 1, "the last argument alone");
    CHECK(remove(ROOT "/ran") != 0);
}

/** Each line has what counts first empty the token, so the one below it is none, and then the other way round. */
static void the_settings_that_win_in_claude_code_say_whether_there_is_a_login(void) {
    static const char *const RISING[] = {USER "/.claude/settings.json", PROJECT "/.claude/settings.json",
                                         PROJECT "/.claude/settings.local.json", MANAGED "/managed-settings.json",
                                         MANAGED "/managed-settings.d/10.json", MANAGED "/managed-settings.d/20.json"};
    enum { FIRST_MANAGED = 3 };
    for (size_t index = 0; index + 1 < sizeof RISING / sizeof *RISING; index++) {
        launch emptied = {.files = {{RISING[index], TOKEN("mine")}, {RISING[index + 1], TOKEN("")}}};
        launch filled = {.files = {{RISING[index], TOKEN("")}, {RISING[index + 1], TOKEN("mine")}}};
        if (index + 1 < FIRST_MANAGED) {
            expect_emptied(&emptied, RISING[index + 1]);
        } else {
            expect_managed_emptied(&emptied, RISING[index + 1]);
        }
        expect_placeholder(&filled, 0, RISING[index + 1]);
    }
    expect_emptied(&(launch){.files = {{RISING[2], TOKEN("mine")}}, .arguments = {"--settings", TOKEN("")}},
                   "argument, local");
    expect_managed_emptied(&(launch){.files = {{RISING[3], TOKEN("")}}, .arguments = {"--settings", TOKEN("mine")}}, "argument");
    expect_placeholder(&(launch){.arguments = {"--settings", TOKEN("mine"), "--settings", "{}"}}, 1, "the last argument alone");
    expect_placeholder(&(launch){.arguments = {"--settings", "{}", "--settings", TOKEN("mine")}}, 0, "the last argument");
}

static void a_login_variable_the_settings_empty_is_none(void) {
    launch key = {.variables = "{\"ANTHROPIC_API_KEY\": \"mine\"}",
                  .files = {{USER "/.claude/settings.json", "{\"env\": {\"ANTHROPIC_API_KEY\": \"\"}}"}}};
    expect_placeholder(&key, 1, "an emptied key");
}

static void the_folder_an_organization_uses_is_that_of_the_system(void) {
    check_text(claude_managed_place(0).folder, IS_WINDOWS ? "C:\\Program Files\\ClaudeCode" : "/etc/claude-code", "folder");
    check_text(claude_managed_place(!IS_WINDOWS).folder,
               IS_WINDOWS ? "C:\\Program Files\\ClaudeCode" : "/Library/Application Support/ClaudeCode", "folder on a Mac");
    CHECK((claude_managed_place(0).machine_key.root != NULL) == IS_WINDOWS);
}

#if defined(_WIN32)

/** A registry of the test's own at path, its policy set to text, which no other program and no real key sees. */
static HKEY open_hive(const wchar_t *path, const wchar_t *text, DWORD kind) {
    HKEY root = NULL;
    CHECK(RegLoadAppKeyW(path, &root, KEY_ALL_ACCESS, 0, 0) == ERROR_SUCCESS);
    CHECK(RegSetKeyValueW(root, L"SOFTWARE\\Policies\\ClaudeCode", L"Settings", kind, text,
                          (DWORD)((wcslen(text) + 1) * sizeof *text)) == ERROR_SUCCESS);
    return root;
}

static void set_policy(HKEY root, const wchar_t *text) {
    CHECK(RegSetKeyValueW(root, L"SOFTWARE\\Policies\\ClaudeCode", L"Settings", REG_EXPAND_SZ, text,
                          (DWORD)((wcslen(text) + 1) * sizeof *text)) == ERROR_SUCCESS);
}

static void the_registry_of_the_user_counts_where_nothing_else_is_managed(const managed_registry_key *key) {
    settings_place managed = {MANAGED "/managed-settings.json", "{}"};
    set_policy((HKEY)key->root, L"{\"env\": {\"ANTHROPIC_AUTH_TOKEN\": \"%mine%\"}}");
    expect_placeholder(&(launch){.user_key = *key}, 0, "the user's");
    expect_placeholder(&(launch){.files = {managed}, .user_key = *key}, 0, "the user's below a file that sets nothing");
    managed.text = "{\"managedSourcesBehavior\": \"merge\", \"wslInheritsWindowsSettings\": true, \"model\": null}";
    expect_placeholder(&(launch){.files = {managed}, .user_key = *key}, 0, "the user's below a file with no policy");
    managed.text = "{\"model\": \"opus\"}";
    expect_placeholder(&(launch){.files = {managed}, .user_key = *key}, 1, "the user's below a managed file");
    set_policy((HKEY)key->root, L"{ broken");
    expect_started(&(launch){.user_key = *key}, "a broken one of the user's");
}

static void a_key_helper_comes_from_the_highest_that_manages_anything(const managed_registry_key *key) {
    settings_place managed = {MANAGED "/managed-settings.json", HELPER("\"none\"")};
    set_policy((HKEY)key->root, L"{\"model\": \"opus\"}");
    expect_placeholder(&(launch){.files = {managed}, .machine_key = *key}, 1, "a file's below the machine's");
    settings_place users = {USER "/.claude/settings.json", HELPER("\"none\"")};
    expect_placeholder(&(launch){.files = {users}, .machine_key = *key}, 0, "the user's own below the machine's");
    set_policy((HKEY)key->root, L"{}");
    expect_placeholder(&(launch){.files = {managed}, .machine_key = *key}, 0, "a file's below one that sets nothing");
}

/** Nothing of this is measured: no Claude Code was started with a policy in a registry. */
static void a_policy_in_the_registry_counts_as_the_documentation_says(void) {
    wchar_t folder[MAX_PATH];
    wchar_t path[MAX_PATH + 32];
    const char *name = claude_managed_place(0).machine_key.name;
    CHECK(GetTempPathW(MAX_PATH, folder) > 0);
    swprintf(path, MAX_PATH + 32, L"%lscc-policy-%lu.hiv", folder, GetCurrentProcessId());
    HKEY root = open_hive(path, L"{\"env\": {\"ANTHROPIC_BASE_URL\": \"https://gateway.example/hidden\"}}", REG_SZ);
    managed_registry_key key = {root, name};
    check_text(name, "the value Settings of HKLM\\SOFTWARE\\Policies\\ClaudeCode", "name");
    expect_managed_address(&(launch){.machine_key = key}, "the machine's");
    expect_managed_address(&(launch){.user_key = key}, "the user's");
    settings_place managed = {MANAGED "/managed-settings.json", TOKEN("")};
    set_policy(root, L"{\"env\": {\"ANTHROPIC_AUTH_TOKEN\": \"%mine%\"}}");
    expect_placeholder(&(launch){.machine_key = key}, 0, "the machine's");
    expect_placeholder(&(launch){.files = {managed}, .machine_key = key}, 0, "the machine's over a managed file");
    set_policy(root, L"{ broken");
    expect_managed_invalid(&(launch){.machine_key = key}, name);
    DWORD number = 1;
    CHECK(RegSetKeyValueW(root, L"SOFTWARE\\Policies\\ClaudeCode", L"Settings", REG_DWORD, &number, sizeof number) == ERROR_SUCCESS);
    expect(&(launch){.machine_key = key},
           "Your organization manages Claude Code here, and the value Settings of HKLM\\SOFTWARE\\Policies\\ClaudeCode" UNSURE,
           ASK, "a number");
    expect_started(&(launch){.user_key = key}, "a number of the user's");
    the_registry_of_the_user_counts_where_nothing_else_is_managed(&key);
    a_key_helper_comes_from_the_highest_that_manages_anything(&key);
    CHECK(RegDeleteKeyValueW(root, L"SOFTWARE\\Policies\\ClaudeCode", L"Settings") == ERROR_SUCCESS);
    expect_started(&(launch){.machine_key = key}, "no value");
    RegCloseKey(root);
    wchar_t log[MAX_PATH + 40];
    (void)DeleteFileW(path);
    for (int index = 1; index <= 2; index++) {
        swprintf(log, MAX_PATH + 40, L"%ls.LOG%d", path, index);
        (void)DeleteFileW(log);
    }
}

#else

static void a_policy_in_the_registry_counts_as_the_documentation_says(void) {}

#endif

/** Claude Code keeps variables in its state file too, which no option takes away. */
static void the_state_file_counts_below_every_other(void) {
    static const char *const OPTIONS[] = {"--restricted", "--bare", "--setting-sources=", "--verbose"};
    settings_place state = {USER "/.claude.json", GATEWAY};
    settings_place user = {USER "/.claude/settings.json", TOKEN("")};
    for (size_t index = 0; index < sizeof OPTIONS / sizeof *OPTIONS; index++) {
        expect_gateway(&(launch){.files = {state}, .arguments = {OPTIONS[index]}}, native(state.path));
    }
    state.text = TOKEN("mine");
    expect_placeholder(&(launch){.files = {state}}, 0, "a login in the state file");
    expect_placeholder(&(launch){.files = {state, user}}, 1, "emptied by the user's file");
    state.text = HELPER("\"none\"");
    expect_placeholder(&(launch){.files = {state}}, 1, "no helper is read there");
    state.text = "{ broken";
    expect_started(&(launch){.files = {state}}, "a broken one, which Claude Code sets aside");
    state.path = PROJECT "/of-the-user/.claude.json";
    state.text = GATEWAY;
    expect_gateway(&(launch){.files = {state}, .variables = "{\"CLAUDE_CONFIG_DIR\": \"" PROJECT "/of-the-user\"}"}, native(state.path));
}

static void an_older_state_file_counts_in_place_of_the_other(void) {
    settings_place state = {USER "/.claude.json", GATEWAY};
    settings_place older = {USER "/.claude/.config.json", GATEWAY};
    settings_place empty = {USER "/.claude/.config.json", "{}"};
    settings_place configured = {PROJECT "/of-the-user/.config.json", GATEWAY};
    expect_gateway(&(launch){.files = {older}}, native(older.path));
    expect_started(&(launch){.files = {empty, state}}, "the other is not read then");
    expect_gateway(&(launch){.files = {configured}, .variables = "{\"CLAUDE_CONFIG_DIR\": \"" PROJECT "/of-the-user\"}"}, native(configured.path));
}

/** Something else has it open for a moment, and Claude Code reads it a moment later. */
static void a_state_file_nobody_can_read_starts_nothing(void) {
    static const char *const FILES[] = {USER "/.claude.json", USER "/.claude/.config.json"};
    for (size_t index = 0; index < sizeof FILES / sizeof *FILES; index++) {
        char message[1024];
        char fix[1024];
        held_file held;
        write_text(FILES[index], GATEWAY);
        snprintf(message, sizeof message, "%s" UNSURE, native(FILES[index]));
        snprintf(fix, sizeof fix, "close what has %s open, or make it a file you may read, then try again", native(FILES[index]));
        if (hold_file(&held, FILES[index])) {
            expect(&(launch){.arguments = {"--restricted"}}, message, fix, "held for long");
        }
        let_go_soon(&held);
        expect_gateway(&(launch){.arguments = {"--verbose"}}, native(FILES[index]));
        await_letting_go(&held);
        CHECK(remove(FILES[index]) == 0);
    }
}

/** Claude Code stops at a broken older state file, and sets only the other aside. */
static void a_broken_older_state_file_starts_nothing(void) {
    settings_place older = {USER "/.claude/.config.json", "{\"env\""};
    settings_place configured = {PROJECT "/of-the-user/.config.json", "{\"env\""};
    expect_invalid(&(launch){.files = {older}}, native(older.path));
    expect_invalid(&(launch){.files = {configured}, .variables = "{\"CLAUDE_CONFIG_DIR\": \"" PROJECT "/of-the-user\"}"}, native(configured.path));
    older.text = " \n";
    expect_started(&(launch){.files = {older}}, "one of blanks, which Claude Code goes by as one that sets nothing");
}

static void a_folder_in_place_of_a_state_file_is_none(void) {
    static const char *const FOLDERS[] = {USER "/.claude.json", USER "/.claude/.config.json"};
    for (size_t index = 0; index < sizeof FOLDERS / sizeof *FOLDERS; index++) {
        CHECK(spisor_make_directories(FOLDERS[index]) == SPISOR_OK);
        expect_started(&(launch){.arguments = {"--verbose"}}, FOLDERS[index]);
        CHECK(REMOVE_FOLDER(FOLDERS[index]) == 0);
    }
}

/** The project's settings files are those of the folder the option names, and no longer those of the start folder. */
static void the_project_may_be_configured_elsewhere(void) {
    static const char *const FILES[] = {"settings.json", "settings.local.json"};
    char there[512];
    char here[512];
    for (size_t index = 0; index < sizeof FILES / sizeof *FILES; index++) {
        snprintf(there, sizeof there, ROOT "/elsewhere/.claude/%s", FILES[index]);
        snprintf(here, sizeof here, PROJECT "/.claude/%s", FILES[index]);
        settings_place elsewhere = {there, GATEWAY};
        expect_gateway(&(launch){.files = {elsewhere}, .arguments = {"--project-config-root", ROOT "/elsewhere"}}, native(there));
        expect_gateway(&(launch){.files = {elsewhere}, .arguments = {"--project-config-root=../elsewhere"}}, native(there));
        expect_started(&(launch){.files = {elsewhere}}, "not named");
        expect_started(&(launch){.files = {{here, GATEWAY}}, .arguments = {"--project-config-root", ROOT "/elsewhere"}}, here);
    }
}

int main(void) {
    an_address_an_organization_manages_is_refused();
    what_claude_code_does_not_read_beside_the_managed_files_is_not_read();
    an_address_in_the_settings_argument_is_refused();
    a_settings_argument_that_sets_no_address_starts();
    a_settings_argument_with_half_a_json_is_a_file_that_is_not_there();
    a_login_in_any_settings_keeps_the_placeholder_out();
    a_login_token_of_the_project_is_nobodys();
    the_settings_that_win_in_claude_code_say_whether_there_is_a_login();
    a_login_variable_the_settings_empty_is_none();
    a_token_the_settings_empty_is_told_or_not_missed();
    the_state_file_counts_below_every_other();
    an_older_state_file_counts_in_place_of_the_other();
    a_state_file_nobody_can_read_starts_nothing();
    a_broken_older_state_file_starts_nothing();
    a_folder_in_place_of_a_state_file_is_none();
    the_project_may_be_configured_elsewhere();
    a_key_helper_is_a_login_and_is_not_run();
    what_an_organization_empties_is_told_as_its_doing();
    only_the_last_settings_argument_before_the_words_of_a_prompt_counts();
    a_value_of_another_option_is_no_option();
    an_option_that_takes_no_other_leaves_it_one();
    behind_an_option_nobody_knows_an_address_is_refused_either_way();
    an_address_behind_the_end_of_the_options_is_refused_as_what_it_may_be();
    a_settings_argument_that_is_no_file_is_never_shown();
    setting_sources_decides_which_files_count();
    restricted_mode_leaves_the_files_out();
    bare_mode_goes_by_fewer_logins();
    a_folder_called_as_a_managed_file_is_passed_by();
    the_folder_an_organization_uses_is_that_of_the_system();
    a_policy_in_the_registry_counts_as_the_documentation_says();
    return check_summary("settings_layers_test");
}
