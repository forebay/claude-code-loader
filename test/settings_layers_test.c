#include <stdio.h>
#include <string.h>

#include "check.h"
#include "environment/environment.h"
#include "environment/managed_settings.h"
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
#define ACCOUNT "{\"oauthAccount\": {\"accountUuid\": \"invented\"}}"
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

static void expect_unreadable(const launch *given, const char *name, const char *form) {
    char message[1024];
    char fix[1024];
    snprintf(message, sizeof message, "%s cannot be read, and Claude Code may still find an address in it and go past "
             "claude-code-proxy, so nothing was started", name);
    snprintf(fix, sizeof fix, "make %s %s, without a comment, a comma after a last item or a \\u0000, or remove it", name, form);
    expect(given, message, fix, name);
}

/** path as the user is told it. */
static const char *native(const char *path) {
    static char text[1024];
    const char *segments[2] = {path, "."};
    char *joined = spisor_path_join(IS_WINDOWS, segments, 2);
    snprintf(text, sizeof text, "%s", joined);
    spisor_memory_release(joined);
    return text;
}

static void an_address_an_organization_manages_is_refused(void) {
    static const char *const FILES[] = {MANAGED "/managed-settings.json", MANAGED "/managed-settings.d/10-gateway.json"};
    for (size_t index = 0; index < sizeof FILES / sizeof *FILES; index++) {
        expect_gateway(&(launch){.files = {{FILES[index], GATEWAY}}}, native(FILES[index]));
        expect_unreadable(&(launch){.files = {{FILES[index], "{ broken"}}}, native(FILES[index]),
                          "a file you may read that holds plain JSON");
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
    expect_gateway(&(launch){.arguments = {"--append-system-prompt", "--", "--settings", GATEWAY}}, named);
    expect_gateway(&(launch){.files = {file}, .arguments = {"--settings", "extra.json"}}, native(PROJECT "/extra.json"));
    expect_gateway(&(launch){.files = {file}, .arguments = {"--settings=./extra.json"}}, native(PROJECT "/extra.json"));
    expect_gateway(&(launch){.files = {file}, .arguments = {"--settings", PROJECT "/extra.json"}}, PROJECT "/extra.json");
    expect_unreadable(&(launch){.arguments = {"--settings", "{\"env\": {},}"}}, named, "plain JSON");
}

/** Claude Code takes it for the name of a file and starts nothing; on Windows no file can even be looked for by it. */
static void a_settings_argument_with_half_a_json_is_a_file_that_is_not_there(void) {
    cJSON *refusal = NULL;
    cJSON *started = start(&(launch){.arguments = {"--settings", "{\"env\":"}}, &refusal);
    CHECK((started == NULL) == IS_WINDOWS);
    cJSON_Delete(refusal);
    cJSON_Delete(started);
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

static void a_login_in_any_settings_keeps_the_placeholder_out(void) {
    static const char *const FILES[] = {USER "/.claude/settings.json", PROJECT "/.claude/settings.json",
                                        PROJECT "/.claude/settings.local.json", MANAGED "/managed-settings.json",
                                        MANAGED "/managed-settings.d/a.json"};
    static const char *const LOGINS[] = {TOKEN("mine"), "{\"env\": {\"ANTHROPIC_AUTH_TOKEN\": 123}}",
                                         "{\"env\": {\"ANTHROPIC_API_KEY\": \"mine\"}}",
                                         "{\"env\": {\"CLAUDE_CODE_OAUTH_TOKEN\": \"mine\"}}"};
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

/** Expects the launch to be refused, as what is called name empties the token and Claude Code has no other login. */
static void expect_emptied(const launch *given, const char *name, const char *label) {
    char message[1024];
    char fix[1024];
    snprintf(message, sizeof message, "%s empties ANTHROPIC_AUTH_TOKEN, and with no login of its own Claude Code then says that "
             "it is not logged in, so nothing was started", name);
    snprintf(fix, sizeof fix, "take ANTHROPIC_AUTH_TOKEN out of the env in %s, or sign in to Claude Code itself", name);
    expect(given, message, fix, label);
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

static void a_token_the_settings_empty_is_told_or_refused(void) {
    const char *user = USER "/.claude/settings.json";
    const char *shared = PROJECT "/.claude/settings.json";
    const char *argument = "the --settings argument";
    char name[1024];
    snprintf(name, sizeof name, "%s", native(user));
    expect_emptied(&(launch){.files = {{user, TOKEN("")}}}, name, "empty");
    expect_emptied(&(launch){.files = {{user, TOKEN("  ")}}}, name, "blank");
    expect_emptied(&(launch){.files = {{user, TOKEN("")}}, .variables = "{\"ANTHROPIC_AUTH_TOKEN\": \"mine\"}"}, name, "a token");
    expect_emptied(&(launch){.arguments = {"--settings", TOKEN("")}}, argument, "the argument");
    expect_emptied(&(launch){.files = {{user, TOKEN("")}, {shared, HELPER("\"\"")}}}, name, "an emptied helper");
    expect_told_of_emptied(&(launch){.files = {{user, EMPTIED_BESIDE("ANTHROPIC_API_KEY")}}}, name, "a key in the settings");
    expect_told_of_emptied(&(launch){.files = {{user, EMPTIED_BESIDE("CLAUDE_CODE_OAUTH_TOKEN")}}}, name, "a login token");
    expect_told_of_emptied(&(launch){.files = {{user, TOKEN("")}, {shared, HELPER("\"none\"")}}}, name, "a helper");
    expect_told_of_emptied(&(launch){.files = {{user, TOKEN("")}, {USER "/.claude.json", ACCOUNT}}}, name, "an account");
    expect_told_of_emptied(&(launch){.arguments = {"--settings", TOKEN("")}, .variables = "{\"ANTHROPIC_API_KEY\": \"mine\"}"},
                           argument, "a key in the environment");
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
    for (size_t index = 0; index + 1 < sizeof RISING / sizeof *RISING; index++) {
        launch emptied = {.files = {{RISING[index], TOKEN("mine")}, {RISING[index + 1], TOKEN("")}}};
        launch filled = {.files = {{RISING[index], TOKEN("")}, {RISING[index + 1], TOKEN("mine")}}};
        expect_emptied(&emptied, native(RISING[index + 1]), RISING[index + 1]);
        expect_placeholder(&filled, 0, RISING[index + 1]);
    }
    expect_emptied(&(launch){.files = {{RISING[2], TOKEN("mine")}}, .arguments = {"--settings", TOKEN("")}},
                   "the --settings argument", "argument, local");
    expect_emptied(&(launch){.files = {{RISING[3], TOKEN("")}}, .arguments = {"--settings", TOKEN("mine")}}, native(RISING[3]),
                   "managed, argument");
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

static void a_policy_in_the_registry_counts_as_a_managed_file(void) {
    wchar_t folder[MAX_PATH];
    wchar_t path[MAX_PATH + 32];
    const char *name = claude_managed_place(0).machine_key.name;
    CHECK(GetTempPathW(MAX_PATH, folder) > 0);
    swprintf(path, MAX_PATH + 32, L"%lscc-policy-%lu.hiv", folder, GetCurrentProcessId());
    HKEY root = open_hive(path, L"{\"env\": {\"ANTHROPIC_BASE_URL\": \"https://gateway.example/hidden\"}}", REG_SZ);
    managed_registry_key key = {root, name};
    check_text(name, "the value Settings of HKLM\\SOFTWARE\\Policies\\ClaudeCode", "name");
    expect_gateway(&(launch){.machine_key = key}, name);
    expect_gateway(&(launch){.user_key = key}, name);
    const wchar_t *token = L"{\"env\": {\"ANTHROPIC_AUTH_TOKEN\": \"%mine%\"}}";
    CHECK(RegSetKeyValueW(root, L"SOFTWARE\\Policies\\ClaudeCode", L"Settings", REG_EXPAND_SZ, token,
                          (DWORD)((wcslen(token) + 1) * sizeof *token)) == ERROR_SUCCESS);
    expect_placeholder(&(launch){.machine_key = key}, 0, "the machine's");
    expect_placeholder(&(launch){.user_key = key}, 0, "the user's");
    settings_place managed = {MANAGED "/managed-settings.json", "{}"};
    expect_placeholder(&(launch){.files = {managed}, .user_key = key}, 1, "the user's below a managed file");
    managed.text = TOKEN("");
    expect_placeholder(&(launch){.files = {managed}, .machine_key = key}, 0, "the machine's over a managed file");
    DWORD number = 1;
    CHECK(RegSetKeyValueW(root, L"SOFTWARE\\Policies\\ClaudeCode", L"Settings", REG_DWORD, &number, sizeof number) == ERROR_SUCCESS);
    expect_unreadable(&(launch){.machine_key = key}, name, "plain JSON");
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

static void a_policy_in_the_registry_counts_as_a_managed_file(void) {}

#endif

int main(void) {
    an_address_an_organization_manages_is_refused();
    what_claude_code_does_not_read_beside_the_managed_files_is_not_read();
    an_address_in_the_settings_argument_is_refused();
    a_settings_argument_that_sets_no_address_starts();
    a_settings_argument_with_half_a_json_is_a_file_that_is_not_there();
    a_login_in_any_settings_keeps_the_placeholder_out();
    the_settings_that_win_in_claude_code_say_whether_there_is_a_login();
    a_login_variable_the_settings_empty_is_none();
    a_token_the_settings_empty_is_told_or_refused();
    a_key_helper_is_a_login_and_is_not_run();
    the_folder_an_organization_uses_is_that_of_the_system();
    a_policy_in_the_registry_counts_as_a_managed_file();
    return check_summary("settings_layers_test");
}
