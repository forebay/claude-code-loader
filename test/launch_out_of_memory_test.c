#include <stdio.h>
#include <string.h>

#include "allocation_failure.h"
#include "check.h"
#include "current_folder.h"
#include "environment/environment.h"
#include "environment/session_settings.h"
#include "environment/settings_arguments.h"
#include "environment/settings_layers.h"
#include "environment/uncounted_settings.h"
#include "launch_providers.h"
#include "launch_settings.h"
#include "model_choices.h"
#include "model_words.h"
#include "spisor/file.h"
#include "spisor/json_allocation.h"
#include "spisor/json_value.h"
#include "system.h"
#include "text.h"
#include "users_environment.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

/**
 * @file
 * Memory running out at each allocation of what reads the settings of a launch and the models: no answer, no refusal that
 * blames something else, nothing kept, and a map that is either as it was or as it was meant to be. The settings service
 * is one of the test's, since the service's own allocations are its own tests' to fail.
 */

#define ROOT SCRATCH_PATH "/launch-memory"
#define USER ROOT "/user"
#define PROJECT ROOT "/project"
#define MANAGED ROOT "/managed"
#define BIG "{\"provider\":\"one\",\"model\":\"big\"}"
#define GONE "{\"provider\":\"one\",\"model\":\"old\"}"
#define MAP_WITH(sonnet) "{\"opus\":[" GONE "," BIG "]" sonnet "}"
#define ROUTING                                                                                                       \
    "{\"tierSourceProvider\":\"p\",\"tierOrder\":[\"opus\",\"sonnet\"],\"tierFallback\":[\"opus\"],"                        \
    "\"tierRegex\":\"^claude-([a-z]+)-\\\\d\",\"nativeModelPattern\":\"^claude-\",\"modelMap\":" MAP_WITH("") "}"
#define DOOR "http://127.0.0.1:40001"
#define MOST_FAILURES 5

static const char *const ARGUMENTS[] = {"--setting-sources", "user,project,local", "--settings=extra.json", "--",
                                        "--settings", "{\"env\":{\"ANTHROPIC_API_KEY\":\"k\"}}"};

static cJSON *variables;
static cJSON *layers;
/** What Claude Code was started with. */
static cJSON *handed_environment;
/** As handed_environment, with a token of the user's own. */
static cJSON *environment_with_token;
/** As handed_environment, with the user's folder, and the same without the header that tells of their address. */
static cJSON *environment_at_home;
static cJSON *environment_without_header;
static cJSON *given_settings;
static cJSON *providers;
static cJSON *choices;
static cJSON *choices_after;
static cJSON *chosen;
static cJSON *seen;
static claude_session session;
static cJSON *stored_routing;
static runtime_config_definition config;
static runtime_config_plugin plugin = SPISOR_INIT(runtime_config_plugin);
static model_place place;
static cJSON *chosen_text;
static runtime_settings_definition settings_service;
static runtime_config_definition door_config;
static settings_sources sources;
static spisor_value_tree door_defaults = SPISOR_INIT(spisor_value_tree);
static spisor_value_tree door_access = SPISOR_INIT(spisor_value_tree);

static void write_text(const char *path, const char *text) {
    char folder[512];
    snprintf(folder, sizeof folder, "%s", path);
    *strrchr(folder, '/') = '\0';
    CHECK(spisor_make_directories(folder) == SPISOR_OK);
    CHECK(spisor_replace_file(path, (const uint8_t *)text, strlen(text)) == SPISOR_OK);
}

static int is_answered(cJSON *answer) {
    int is_there = answer != NULL;
    cJSON_Delete(answer);
    return is_there;
}

static int read_layers(cJSON **refusal) {
    return is_answered(claude_settings_layers(&session, refusal));
}

static int read_logins(cJSON **refusal) {
    (void)refusal;
    return is_answered(environment_with_logins_of(variables, layers));
}

static int start(const claude_session *launched, cJSON **refusal) {
    claude_models models;
    int has_started = is_answered(claude_environment(launched, &models, refusal));
    claude_models_end(&models);
    return has_started;
}

/** With a login, so that the user is told of the token the project empties. */
static int start_told(cJSON **refusal) {
    return start(&session, refusal);
}

/** Starts with arguments that are refused; what answers is the refusal. */
static int start_refused(const char *const *arguments, cJSON **refusal) {
    claude_session refused = session;
    refused.arguments = arguments;
    refused.argument_count = 2;
    CHECK(!start(&refused, refusal));
    int is_refused = is_answered(*refusal);
    *refusal = NULL;
    return is_refused;
}

/** The token emptied is the only login there is, so the placeholder is handed over and the settings are carried. */
static int start_emptied(cJSON **refusal) {
    static const char *const EMPTYING[] = {"--settings", "{\"env\":{\"ANTHROPIC_AUTH_TOKEN\":\"\",\"ANTHROPIC_MODEL\":\"m\",\"HTTPS_PROXY\":\"p\"},"
                                             "\"apiKeyHelper\":\"\",\"hooks\":{\"command\":\"claude\"}}"};
    claude_session emptied = session;
    emptied.arguments = EMPTYING;
    emptied.argument_count = 2;
    return start(&emptied, refusal);
}

static int start_invalid(cJSON **refusal) {
    static const char *const INVALID[] = {"--settings", "{,}"};
    return start_refused(INVALID, refusal);
}

static int start_elsewhere(cJSON **refusal) {
    static const char *const ELSEWHERE[] = {"--", "--settings={\"env\":{\"ANTHROPIC_BASE_URL\":\"https://gateway.example\"}}"};
    return start_refused(ELSEWHERE, refusal);
}

/** What Claude Code is handed in place of the user's `--settings`, with a rule to write out. */
static int hand_settings(cJSON **refusal) {
    return is_answered(session_settings(&session, given_settings, variables, variables, refusal));
}

static int settle_whom_it_asks(cJSON **refusal) {
    (void)refusal;
    cJSON *environment = cJSON_Duplicate(variables, 1);
    int is_settled = environment != NULL && settle_environment(environment);
    cJSON_Delete(environment);
    return is_settled;
}

static int look_for_uncounted(cJSON **refusal) {
    return is_answered(uncounted_settings(&session, layers, refusal));
}

static int hand_arguments(cJSON **refusal) {
    (void)refusal;
    return is_answered(arguments_with_settings(ARGUMENTS, session.argument_count, "ours"));
}

static int read_choices(cJSON **refusal) {
    return is_answered(model_choices(&place, refusal));
}

static model_change change_of_sonnet(void) {
    return (model_change){"sonnet", seen, 0, chosen, NULL};
}

static int look_ahead(cJSON **refusal) {
    model_change change = change_of_sonnet();
    return is_answered(model_choices_after(&place, &change, refusal));
}

static int change_sonnet(cJSON **refusal) {
    model_change change = change_of_sonnet();
    return is_answered(change_models(&place, &change, refusal));
}

static spisor_status get_routing(void *context, const runtime_config_plugin *asked, const runtime_config_get_argument *argument,
                                 spisor_value_tree *value, spisor_refusal *refusal) {
    (void)context, (void)asked, (void)argument, (void)refusal;
    return spisor_value_of_json(stored_routing, value);
}

static spisor_status set_map(void *context, const runtime_config_plugin *asked, const runtime_settings_change *change,
                             runtime_config_set_answer *answer, spisor_refusal *refusal) {
    cJSON *map = NULL;
    (void)context, (void)asked, (void)answer, (void)refusal;
    spisor_status status = spisor_json_of_value(change->value, &map);
    if (status == SPISOR_OK && !cJSON_ReplaceItemInObjectCaseSensitive(stored_routing, "modelMap", map)) {
        cJSON_Delete(map);
        return SPISOR_OUT_OF_MEMORY;
    }
    return status;
}

static spisor_status note_nothing(void *context, const runtime_config_plugin *asked, const runtime_config_get_argument *argument,
                                  runtime_config_note_answer *answer, spisor_refusal *refusal) {
    (void)context, (void)asked, (void)argument, (void)answer, (void)refusal;
    return SPISOR_NONE;
}

static spisor_status note_a_loss(void *context, const runtime_config_plugin *asked, const runtime_config_get_argument *argument,
                                 runtime_config_note_answer *answer, spisor_refusal *refusal) {
    (void)context, (void)asked, (void)argument, (void)refusal;
    answer->note = "it is lost";
    return SPISOR_OK;
}

static void keep_note(void *context, runtime_config_note_answer *answer) {
    (void)context, (void)answer;
}

/** Any text for the front door's settings. */
static spisor_status get_text(void *context, const runtime_config_plugin *asked, const runtime_config_get_argument *argument,
                              spisor_value_tree *value, spisor_refusal *refusal) {
    (void)context, (void)asked, (void)argument, (void)refusal;
    return spisor_value_of_json(chosen_text, value);
}

static spisor_status get_all(void *context, const runtime_settings_scope *scope, spisor_value_tree *values, spisor_refusal *refusal) {
    (void)context, (void)scope, (void)refusal;
    return spisor_value_of_json(stored_routing, values);
}

static int read_settings_from(const runtime_layers_front_door *door, cJSON **refusal) {
    launch_settings read;
    int is_read = launch_settings_read(&sources, door, &read, refusal);
    launch_settings_end(&read);
    return is_read;
}

static int read_launch_settings(cJSON **refusal) {
    const runtime_layers_front_door door = {.config = &door_defaults.root, .access = &door_access.root};
    return read_settings_from(&door, refusal);
}

static int refuse_an_undescribed_door(cJSON **refusal) {
    const runtime_layers_front_door door = {0};
    CHECK(!read_settings_from(&door, refusal));
    int is_refused = is_answered(*refusal);
    *refusal = NULL;
    return is_refused;
}

static int find_folder(cJSON **refusal) {
    char *folder = current_folder(refusal);
    int is_there = folder != NULL;
    spisor_memory_release(folder);
    return is_there;
}

int spisor_program_layers_look(spisor_program_layers *opened, runtime_layers_look_answer *looked) {
    static const runtime_layers_plugin PLUGINS[] = {{.id = "one", .standing = RUNTIME_LAYERS_AWAITED},
                                                    {.id = "two", .standing = RUNTIME_LAYERS_AWAITED},
                                                    {.id = "three", .standing = RUNTIME_LAYERS_NOT_INSTALLED},
                                                    {.id = "four", .standing = RUNTIME_LAYERS_INSTALLED_SINCE},
                                                    {.id = "five", .standing = RUNTIME_LAYERS_SERVES}};
    (void)opened;
    *looked = (runtime_layers_look_answer)SPISOR_INIT(runtime_layers_look_answer);
    looked->plugins = PLUGINS;
    looked->plugin_count = sizeof PLUGINS / sizeof *PLUGINS;
    return 1;
}

void spisor_program_layers_release_look(spisor_program_layers *opened, runtime_layers_look_answer *looked) {
    (void)opened, (void)looked;
}

int spisor_program_layers_may_offer(const runtime_layers_plugin *seen_plugin, const char *capability) {
    (void)seen_plugin;
    return strcmp(capability, "forebay.connector") == 0;
}

static int look_at_providers(cJSON **refusal) {
    launch_providers looked;
    (void)refusal;
    int is_known = launch_providers_look(NULL, &looked);
    if (is_known) {
        check_text(looked.now.awaited, "one, two", "awaited");
        check_text(looked.now.not_installed, "three", "not installed");
        check_text(looked.now.installed_since, "four", "installed since");
        CHECK(looked.now.is_any_enabled && looked.now.is_any_ready);
    }
    launch_providers_end(&looked);
    return is_known;
}

/** What the layers answer inside a launch that changed the user's address and proxy. */
int spisor_program_find_users_environment(spisor_program *program, const spisor_program_layers_launch *launch,
                                          spisor_program_users_environment *users, cJSON **refusal) {
    static const char *const KEPT[] = {"ANTHROPIC_BASE_URL", "HTTPS_PROXY", "ANTHROPIC_API_KEY"};
    (void)program;
    *refusal = NULL;
    *users = (spisor_program_users_environment){cJSON_Duplicate(launch->environment, 1), cJSON_CreateStringArray(KEPT, 3), 0};
    return users->variables != NULL && users->kept != NULL;
}

void spisor_program_free_users_environment(spisor_program_users_environment *users) {
    cJSON_Delete(users->variables);
    cJSON_Delete(users->kept);
}

int spisor_program_add_launch_note(spisor_program *program, const spisor_program_layers_launch *launch, cJSON *environment,
                                   const cJSON *users, const cJSON *secrets, cJSON **refusal) {
    (void)program, (void)launch, (void)users;
    *refusal = NULL;
    char *text = cJSON_PrintUnformatted(secrets);
    int is_added = text != NULL && cJSON_AddStringToObject(environment, "NOTE", text) != NULL;
    cJSON_free(text);
    return is_added;
}

static int find_users_environment(cJSON **refusal) {
    users_variables users;
    int is_known = users_environment(NULL, handed_environment, &users, refusal);
    if (is_known) {
        CHECK(users.is_address_lost && json_text(users.found.variables, "ANTHROPIC_BASE_URL") == NULL);
        CHECK(json_text(users.found.variables, "ANTHROPIC_CUSTOM_HEADERS") == NULL);
    }
    users_environment_end(&users);
    return is_known;
}

static int find_users_gateway(cJSON **refusal) {
    users_variables users;
    int is_known = users_environment(NULL, environment_with_token, &users, refusal);
    if (is_known) {
        CHECK(!users.is_address_lost);
        check_text(json_text(users.found.variables, "ANTHROPIC_BASE_URL"), "u", "the user's address");
        check_text(json_text(users.found.variables, "ANTHROPIC_AUTH_TOKEN"), "t", "the token for it");
        check_text(json_text(users.found.variables, "ANTHROPIC_CUSTOM_HEADERS"), "x-mine: 1", "the user's headers");
    }
    users_environment_end(&users);
    return is_known;
}

/** Past the front door, with no login but that of the settings. */
static int find_users_past_door(cJSON **refusal) {
    users_variables users;
    claude_session typed = session;
    typed.environment = environment_at_home;
    int is_known = users_environment_past_door(NULL, &typed, &users, refusal);
    if (is_known) {
        CHECK(!users.is_address_lost);
        check_text(json_text(users.found.variables, "ANTHROPIC_BASE_URL"), "u", "the user's address past the front door");
    }
    users_environment_end(&users);
    return is_known;
}

/** Past the front door with that login and no header that tells of the address; what answers is the refusal. */
static int refuse_users_past_door(cJSON **refusal) {
    users_variables users;
    claude_session typed = session;
    typed.environment = environment_without_header;
    CHECK(!users_environment_past_door(NULL, &typed, &users, refusal));
    users_environment_end(&users);
    int is_refused = is_answered(*refusal);
    *refusal = NULL;
    return is_refused;
}

static int tell_of_users(cJSON **refusal) {
    users_variables users;
    int is_known = users_environment(NULL, handed_environment, &users, refusal);
    cJSON *lines = is_known ? cJSON_CreateArray() : NULL;
    int is_told = lines != NULL && tell_users_environment(&users, users.found.variables, 0, lines);
    users_environment_end(&users);
    if (is_told) {
        check_text(cJSON_GetStringValue(cJSON_GetArrayItem(lines, 0)),
                   "the cc around this one changed what you had and noted only the names, since a secret may be in it; "
                   "this cc goes by what that one left in HTTPS_PROXY and does not use your ANTHROPIC_BASE_URL, nor a key, a token or headers you had for it: "
                   "for these, run it in a window outside this session",
                   "what the user is told");
    }
    cJSON_Delete(lines);
    return is_told;
}

static int add_note(cJSON **refusal) {
    const users_variables users = {{variables, NULL, 0}, 1, 1};
    cJSON *environment = cJSON_Duplicate(handed_environment, 1);
    int is_added = environment != NULL && add_note_without_secrets(NULL, environment, &users, refusal);
    if (is_added) {
        check_text(json_text(environment, "NOTE"),
                   "[\"ANTHROPIC_API_KEY\",\"HTTPS_PROXY\",\"ANTHROPIC_CUSTOM_HEADERS\",\"ANTHROPIC_BASE_URL\"]", "what is noted by name");
    }
    cJSON_Delete(environment);
    return is_added;
}

static void expect_whole_map(void) {
    const cJSON *stored = member(stored_routing, "modelMap");
    cJSON *before = cJSON_Parse(MAP_WITH(""));
    cJSON *after = cJSON_Parse(MAP_WITH(",\"sonnet\":[" BIG "]"));
    CHECK(cJSON_Compare(stored, before, 1) || cJSON_Compare(stored, after, 1));
    cJSON_Delete(after);
    cJSON_Delete(before);
}

static void store_map(void) {
    cJSON_Delete(stored_routing);
    stored_routing = cJSON_Parse(ROUTING);
}

static void end_change(void) {
    expect_whole_map();
    store_map();
}

static int is_said(char *text, int is_out_of_memory) {
    int is_there = text != NULL;
    CHECK(is_there != is_out_of_memory);
    spisor_memory_release(text);
    return is_there;
}

static const cJSON *opus(void) {
    return cJSON_GetArrayItem(member(choices, "slots"), 0);
}

#define SAYING(name, call)                                                                                            \
    static int name(cJSON **refusal) {                                                                                 \
        int is_out_of_memory = 0;                                                                                      \
        (void)refusal;                                                                                                 \
        char *text = call;                                                                                             \
        return is_said(text, is_out_of_memory);                                                                        \
    }
SAYING(say_entry, model_entry_said(cJSON_GetArrayItem(member(opus(), "chain"), 0), &MODEL_CLAUDE_LOGIN, &is_out_of_memory))
SAYING(say_answer, model_answer_said(opus(), &MODEL_CLAUDE_LOGIN, &is_out_of_memory))
SAYING(say_gone, model_gone_said(opus(), &MODEL_CLAUDE_LOGIN, &is_out_of_memory))
SAYING(say_change, model_change_said(choices, choices_after, &MODEL_CLAUDE_LOGIN, &is_out_of_memory))
SAYING(say_offer, model_check_offer(choices, &MODEL_CLAUDE_LOGIN, &is_out_of_memory))

typedef struct subject {
    const char *label;
    /** Whether it answered; the answer is freed. */
    int (*run)(cJSON **refusal);
    /** Checks what it left and puts back what was there; NULL for nothing. */
    void (*end)(void);
} subject;

/** Runs subject with the given allocation failing; 0 once none failed. */
static int run_failing(const subject *subject, allocation_failure_mode mode, uint64_t attempt) {
    int64_t blocks = spisor_memory_live_blocks();
    cJSON *refusal = NULL;
    fail_allocation(mode, attempt);
    int has_answered = subject->run(&refusal);
    int has_failed = spisor_memory_failed();
    spisor_memory_fail_at(0);
    if (has_answered == has_failed || refusal != NULL) {
        fprintf(stderr, "%s, failing allocation %llu%s: %s\n", subject->label, (unsigned long long)attempt,
                allocation_failure_mode_name(mode), refusal != NULL ? json_text(refusal, "message") : has_answered ? "an answer" : "none");
        check_failures++;
    }
    cJSON_Delete(refusal);
    if (subject->end != NULL) {
        subject->end();
    }
    if (spisor_memory_live_blocks() != blocks) {
        fprintf(stderr, "%s, failing allocation %llu%s: %d blocks are kept\n", subject->label, (unsigned long long)attempt,
                allocation_failure_mode_name(mode), (int)(spisor_memory_live_blocks() - blocks));
        check_failures++;
    }
    return has_failed;
}

static void everything_answers_whole_or_not(allocation_failure_mode mode) {
    static const subject SUBJECTS[] = {{"layers", read_layers, NULL},
                                       {"logins", read_logins, NULL},
                                       {"a start", start_told, NULL},
                                       {"an emptied token", start_emptied, NULL},
                                       {"settings handed over", hand_settings, NULL}, {"whom Claude Code asks", settle_whom_it_asks, NULL},
                                       {"arguments", hand_arguments, NULL},
                                       {"what does not count", look_for_uncounted, NULL},
                                       {"a broken argument", start_invalid, NULL},
                                       {"an address behind --", start_elsewhere, NULL},
                                       {"choices", read_choices, NULL},
                                       {"look ahead", look_ahead, NULL},
                                       {"change", change_sonnet, end_change},
                                       {"entry", say_entry, NULL},
                                       {"answer", say_answer, NULL},
                                       {"gone", say_gone, NULL},
                                       {"change said", say_change, NULL},
                                       {"offer", say_offer, NULL},
                                       {"settings", read_launch_settings, NULL},
                                       {"an undescribed front door", refuse_an_undescribed_door, NULL},
                                       {"folder", find_folder, NULL},
                                       {"providers", look_at_providers, NULL},
                                       {"the user's environment", find_users_environment, NULL},
                                       {"the user's gateway", find_users_gateway, NULL},
                                       {"the user's gateway past the door", find_users_past_door, NULL},
                                       {"no gateway past the door", refuse_users_past_door, NULL},
                                       {"what they are told of it", tell_of_users, NULL},
                                       {"note", add_note, NULL}};
    for (size_t index = 0; index < sizeof SUBJECTS / sizeof *SUBJECTS; index++) {
        int failures = check_failures;
        uint64_t attempt = 1;
        while (check_failures < failures + MOST_FAILURES && run_failing(&SUBJECTS[index], mode, attempt)) {
            attempt++;
        }
        CHECK(attempt > 1);
    }
}

static void open_session(void) {
    given_settings = cJSON_Parse("{\"env\":{\"OTHER\":\"x\"},\"permissions\":{\"deny\":[\"Read(/x)\"]}}");
    write_text(USER "/.claude/settings.json", "{\"env\":{\"ANTHROPIC_AUTH_TOKEN\":\"a\",\"NUMBER\":1},\"apiKeyHelper\":\"none\"}");
    write_text(PROJECT "/extra.json", "{\"env\":{\"CLAUDE_CODE_OAUTH_TOKEN\":\"o\",\"ANTHROPIC_AUTH_TOKEN\":\"\"}}");
    write_text(MANAGED "/managed-settings.json", "{\"env\":{\"OTHER\":\"x\"}}");
    write_text(MANAGED "/managed-settings.d/b.json", "{}");
    write_text(MANAGED "/managed-settings.d/a.json", "{}");
    variables = cJSON_CreateObject();
    cJSON_AddStringToObject(variables, IS_WINDOWS ? "USERPROFILE" : "HOME", USER);
    handed_environment = cJSON_Parse("{\"ANTHROPIC_API_KEY\":\"\",\"ANTHROPIC_BASE_URL\":\"" DOOR "\",\"CLAUDE_CODE_LOADER_ADDRESS\":\"" DOOR "\",\"HTTPS_PROXY\":\"p\","
                           "\"ANTHROPIC_CUSTOM_HEADERS\":\"x-mine: 1\\nx-claude-code-proxy-upstream: u\"}");
    environment_with_token = cJSON_Duplicate(handed_environment, 1);
    cJSON_AddStringToObject(environment_with_token, "ANTHROPIC_AUTH_TOKEN", "t");
    environment_at_home = cJSON_Duplicate(handed_environment, 1);
    cJSON_AddStringToObject(environment_at_home, IS_WINDOWS ? "USERPROFILE" : "HOME", USER);
    environment_without_header = cJSON_Duplicate(environment_at_home, 1);
    cJSON_DeleteItemFromObject(environment_without_header, "ANTHROPIC_CUSTOM_HEADERS");
    session = (claude_session){.environment = variables, .folder = PROJECT, .arguments = ARGUMENTS, .argument_count = 6,
                               .managed = {.folder = MANAGED}, .address = DOOR, .door = {DOOR, "Bearer placeholder"},
                               .loader_id = "claude-code-loader", .cache = ROOT "/cache"};
}

static void open_models(void) {
    config = *(const runtime_config_definition *)runtime_config_definition_of();
    config.get = get_routing;
    config.set = set_map;
    config.note = note_nothing;
    providers = cJSON_Parse("[{\"name\":\"one\",\"models\":[{\"id\":\"big\",\"name\":\"Big\"}]},{\"name\":\"two\",\"models\":null}]");
    place = (model_place){forebay_routing_definition_of(), &config, &plugin, providers, 1};
    chosen = cJSON_Parse(BIG);
    seen = cJSON_CreateArray();
}

static void open_settings(void) {
    static char home[] = USER "/.claude";
    static char portable[] = ROOT "/portable";
    cJSON *said = cJSON_Parse("{\"config\":{\"defaults\":{\"upstream\":\"u\"}},\"access\":[{\"kind\":\"network\"}]}");
    CHECK(spisor_value_of_json(member(said, "config"), &door_defaults) == SPISOR_OK);
    CHECK(spisor_value_of_json(member(said, "access"), &door_access) == SPISOR_OK);
    cJSON_Delete(said);
    settings_service = *(const runtime_settings_definition *)runtime_settings_definition_of();
    settings_service.all = get_all;
    door_config = config;
    door_config.get = get_text;
    door_config.note = note_a_loss;
    door_config.release_note_answer = keep_note;
    chosen_text = cJSON_CreateString("a text");
    sources = (settings_sources){&settings_service, &door_config, home, portable};
}

#if defined(_WIN32)

static HKEY hive;
static wchar_t hive_path[MAX_PATH + 32];

/** A registry of the test's own, in a file of its own. */
static void open_registry(void) {
    static const wchar_t POLICY[] = L"{\"env\":{\"OTHER\":\"x\"}}";
    wchar_t folder[MAX_PATH];
    CHECK(GetTempPathW(MAX_PATH, folder) > 0);
    swprintf(hive_path, MAX_PATH + 32, L"%lscc-memory-%lu.hiv", folder, GetCurrentProcessId());
    CHECK(RegLoadAppKeyW(hive_path, &hive, KEY_ALL_ACCESS, 0, 0) == ERROR_SUCCESS);
    CHECK(RegSetKeyValueW(hive, L"SOFTWARE\\Policies\\ClaudeCode", L"Settings", REG_SZ, POLICY, sizeof POLICY) == ERROR_SUCCESS);
    session.managed.machine_key = (managed_registry_key){hive, "a policy"};
}

static void close_registry(void) {
    wchar_t log[MAX_PATH + 40];
    RegCloseKey(hive);
    (void)DeleteFileW(hive_path);
    for (int index = 1; index <= 2; index++) {
        swprintf(log, MAX_PATH + 40, L"%ls.LOG%d", hive_path, index);
        (void)DeleteFileW(log);
    }
}

#else

static void open_registry(void) {}

static void close_registry(void) {}

#endif

int main(void) {
    spisor_json_use_library_allocator();
    cJSON *refusal = NULL;
    open_session();
    open_registry();
    open_models();
    open_settings();
    store_map();
    layers = claude_settings_layers(&session, &refusal);
    choices = model_choices(&place, &refusal);
    model_change taken_out = {"opus", member(opus(), "stored"), 1, NULL, NULL};
    choices_after = model_choices_after(&place, &taken_out, &refusal);
    CHECK(layers != NULL && choices != NULL && choices_after != NULL);
    in_every_failure_mode(everything_answers_whole_or_not);
    cJSON_Delete(layers);
    cJSON_Delete(given_settings);
    cJSON_Delete(choices);
    cJSON_Delete(choices_after);
    cJSON_Delete(chosen);
    cJSON_Delete(seen);
    cJSON_Delete(providers);
    cJSON_Delete(environment_with_token);
    cJSON_Delete(environment_at_home);
    cJSON_Delete(environment_without_header);
    cJSON_Delete(handed_environment);
    cJSON_Delete(variables);
    cJSON_Delete(stored_routing);
    cJSON_Delete(chosen_text);
    spisor_value_release(&door_defaults);
    spisor_value_release(&door_access);
    close_registry();
    return check_summary("launch_out_of_memory_test");
}
