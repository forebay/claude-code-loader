#if !defined(_WIN32)
#define _XOPEN_SOURCE 700
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE
#endif
#endif

#include <ctype.h>
#include <math.h>

#include "native_host_fixture.h"

#include "claude_world.h"
#include "directory_tree.h"
#include "http_fixture.h"
#include "system.h"
#include "told_lines.h"

#if !defined(_WIN32)
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include "terminal_run.h"
#endif

/**
 * @file
 * The loader as an install leaves it starts a stand-in for Claude Code. What forms the layers is a stand-in too
 * (stand_in_layers.c), but for the loader as it is built, which opens them through the installed runtime.
 */

#define WAIT_MILLISECONDS 60000
#define STOPPED_CODE 130
#define AT_ONCE_MILLISECONDS 8000
/** Until the front door was asked, once the layers are open. */
#define ASKED_MILLISECONDS 1500
/** Less than what is left of a question nobody answers, with room for a computer at work. */
#define STOPPED_MILLISECONDS 5000
#define HELD_MILLISECONDS 12000
/** Less than the 3 seconds the front door has to tell sizes, 300 milliseconds of them gone. */
#define LEARNING_MILLISECONDS 2400
/** The front door is started again after each of three ends, at once, after 2 and after 8 seconds. */
#define ENDS_UNTIL_GIVEN_UP 4
#define ADDRESS "http://127.0.0.1:1"
#define ASKED_ADDRESS ADDRESS "/an-entry-nobody-is-told"
#define FOREIGN "https://gateway.example"
#define DOOR(rest) "{\"authorization\": \"Bearer placeholder\"" rest "}"
#define CONFIG                                                                                                        \
    ", \"config\": {\"defaults\": {\"upstream\": \"https://api.anthropic.com\", \"routing\": {\"defaultOutput\": 64000}}}, "    \
    "\"access\": [{\"kind\": \"network\", \"target\": \"setting:upstream\", \"mode\": \"connect\"}]"

typedef struct started_loader {
    program run;
    cJSON *claude;
} started_loader;

static char *loader_path(const host_world *world) {
    char *key = runtime_executable_key(CLAUDE_LOADER, runtime_platform_key());
    const char *segments[5] = {world->base.cache, "bundles", CLAUDE_LOADER, CLAUDE_LOADER_VERSION, key};
    char *path = runtime_joined_segments(segments, 5);
    spisor_memory_release(key);
    return path;
}

static void put_claude_on_the_path(const host_world *world) {
    char *claude = runtime_joined(world->bin, "claude" EXECUTABLE_ENDING);
    copy_file(STAND_IN_CLAUDE_PATH, claude);
    spisor_memory_release(claude);
}

static void set_door(const host_world *world, const char *door) {
    write_in(world->signals, "door.json", door);
}

static void set_whole_door(const host_world *world) {
    set_door(world, DOOR(", \"address\": \"" ADDRESS "\", \"askedAddress\": \"" ASKED_ADDRESS "\"" CONFIG));
}

/** Lists the front door as a plugin with actions, which the host of its language runs. */
static void list_acting_front_door(install_base *base) {
    static const char *const HOST = "{\"entry\": \"program" EXECUTABLE_ENDING "\", \"runtime\": \"native\"}";
    static const char *const MANIFEST_WITH_ACTIONS =
        "{\"id\": \"" FRONT_DOOR "\", \"version\": \"1.0.0\", \"language\": \"fixture-one\", \"actions\": {"
        "\"render\": {\"label\": \"Render\", \"inputs\": {\"name\": {\"label\": \"Name\", \"type\": \"text\"}}}, "
        "\"sign-in\": {\"label\": \"Sign in\", \"inputs\": {\"key\": {\"label\": \"Key\", \"type\": \"secret\"}}}, "
        "\"exit-5\": {\"label\": \"Fail\"}}" CONFIG "}";
    list_language_host(base, "fixture-one", "native", "1.0.0", HOST);
    cJSON *files = cJSON_GetObjectItemCaseSensitive(listed_version(base, "fixture-one-host", "1.0.0"), "files");
    cJSON_AddItemToObject(files, "program" EXECUTABLE_ENDING,
                          served_copy(base, "fixture-one-host", "1.0.0", "program" EXECUTABLE_ENDING, LAYER_FIXTURE_PATH));
    list_file(base, catalog_item(base, FRONT_DOOR, "plugin", "fixture-one", "1.0.0"), FRONT_DOOR, "1.0.0", "plugin.json",
              MANIFEST_WITH_ACTIONS, 0);
}

static void start_launch_world(host_world *world, const char *label, const char *loader) {
    start_claude_world(world, label);
    put_claude_on_the_path(world);
    list_acting_front_door(&world->base);
    list_loader_program_at(&world->base, loader);
    write_catalog(&world->base);
    expect_install(world, NULL, 0, NULL, label);
    set_whole_door(world);
}

static void forget_signal(const host_world *world, const char *name) {
    char *path = runtime_joined(world->signals, name);
    (void)runtime_remove_file_entry(path);
    spisor_memory_release(path);
}

static void forget_launch(const host_world *world) {
    static const char *const LEFT[] = {"claude.json", "claude.interrupted", "layers.log", "layers.opening.reached",
                                       "layers.leaving.reached", "layers.noting.reached", "claude.running.reached"};
    for (size_t index = 0; index < sizeof LEFT / sizeof *LEFT; index++) {
        forget_signal(world, LEFT[index]);
    }
}

/** The process of the front door that says it is ready, NAN for none and for one that only planned its run. */
static double process_of_front_door(const host_world *world) {
    cJSON *ready = json_in(world->base.state, "processes/" CLAUDE_LOADER ".ready.json");
    int is_planned = cJSON_HasObjectItem(ready, "planned");
    double process = is_planned ? NAN : cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(ready, "pid"));
    cJSON_Delete(ready);
    return process;
}

static void await_signal(const host_world *world, const char *name) {
    double since = runtime_now_milliseconds();
    while (!exists_in(world->signals, name) && runtime_now_milliseconds() - since < WAIT_MILLISECONDS) {
        runtime_pause_milliseconds(20);
    }
    if (!exists_in(world->signals, name)) {
        fprintf(stderr, "%s never came\n", name);
        check_failures++;
    }
}

static void set_variable(cJSON *environment, const char *name, const char *value) {
    if (IS_WINDOWS) {
        cJSON_DeleteItemFromObject(environment, name);
    } else {
        cJSON_DeleteItemFromObjectCaseSensitive(environment, name);
    }
    cJSON_AddStringToObject(environment, name, value);
}

/** Starts the loader with the NULL-ended words in environment; not detached, so Ctrl+C reaches it. */
static void begin_in(host_world *world, started_loader *started, const char *const *words, const cJSON *environment) {
    char streams[32];
    char *path = loader_path(world);
    cJSON *list = strings_of(words);
    forget_launch(world);
    started->claude = NULL;
    snprintf(streams, sizeof streams, "launch-%d", ++world->runs);
    prepare_program(&started->run, world->streams, streams);
    program_start(&started->run, path, list, environment, world->base.root, 0);
    cJSON_Delete(list);
    spisor_memory_release(path);
}

/** begin_in with variable, NULL for none, set to value. */
static void begin(host_world *world, started_loader *started, const char *const *words, const char *variable,
                  const char *value) {
    cJSON *environment = world_environment(world);
    if (variable != NULL) {
        set_variable(environment, variable, value);
    }
    begin_in(world, started, words, environment);
    cJSON_Delete(environment);
}

/** Waits for the loader and expects it to end with code; what Claude Code was started with is in started then. */
static void end(host_world *world, started_loader *started, int code, const char *label) {
    int answered = program_finish(&started->run, WAIT_MILLISECONDS);
    if (answered != code) {
        fprintf(stderr, "%s: answered %d, not %d: %s\n%s\n", label, answered, code, started->run.err, started->run.out);
        check_failures++;
    }
    started->claude = exists_in(world->signals, "claude.json") ? json_in(world->signals, "claude.json") : NULL;
}

static void launch_with(host_world *world, started_loader *started, const char *const *words, const char *variable,
                        const char *value, int code) {
    begin(world, started, words, variable, value);
    end(world, started, code, words[1] == NULL ? words[0] : words[1]);
}

static void forget(started_loader *started) {
    cJSON_Delete(started->claude);
    program_free(&started->run);
}

/** Expects the lines of what the layers were asked for to be log. */
static void expect_log(const host_world *world, const char *log, const char *label) {
    char *told = text_in(world->signals, "layers.log");
    check_text(told == NULL ? "" : told, log, label);
    spisor_memory_release(told);
}

static const char *variable_of(const started_loader *started, const char *name) {
    return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(
        cJSON_GetObjectItemCaseSensitive(started->claude, "environment"), name));
}

/** Expects nothing to have started and the refusal to say said and fix. */
static void expect_refused(host_world *world, started_loader *started, const char *said, const char *fix, const char *label) {
    if (started->claude != NULL) {
        fprintf(stderr, "%s: Claude Code was started\n", label);
        check_failures++;
    }
    expect_contains(started->run.err, said, label);
    expect_contains(started->run.err, fix, label);
    CHECK(strstr(started->run.err, "an-entry-nobody-is-told") == NULL);
    (void)world;
    forget(started);
}

static int is_there(const char *path) {
    return path != NULL && spisor_probe_file(path) == SPISOR_FILE_PRESENT;
}

static const char *set_for(const started_loader *started, const char *name) {
    const cJSON *settings = cJSON_GetObjectItemCaseSensitive(started->claude, "settings");
    const char *value = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(settings, "env"), name));
    return value == NULL ? "unset" : value;
}

/** Expects what Claude Code was started with, behind the settings of the loader's own, whose file is gone by now. */
static void expect_arguments(const started_loader *started, const char *const *arguments, const char *label) {
    cJSON *expected = strings_of(arguments);
    cJSON *found = cJSON_GetObjectItemCaseSensitive(started->claude, "arguments");
    char *wanted = cJSON_PrintUnformatted(expected);
    const char *option = cJSON_GetStringValue(cJSON_GetArrayItem(found, 0));
    check_text(option == NULL ? "none" : option, "--settings", label);
    CHECK(!is_there(cJSON_GetStringValue(cJSON_GetArrayItem(found, 1))));
    cJSON_DeleteItemFromArray(found, 0);
    cJSON_DeleteItemFromArray(found, 0);
    char *handed = cJSON_PrintUnformatted(found);
    check_text(handed == NULL ? "nothing was started" : handed, wanted, label);
    cJSON_free(handed);
    cJSON_free(wanted);
    cJSON_Delete(expected);
}

static void it_starts_claude_code_with_what_was_typed(host_world *world) {
    static const char *const CONTINUE[] = {"open", "--continue", NULL};
    static const char *const LOADER[] = {"open", "--", "loader", "action", NULL};
    static const char *const CODES[] = {"0", "7", "255"};
    started_loader started;
    char log[128];
    launch_with(world, &started, CONTINUE, NULL, NULL, 0);
    expect_arguments(&started, CONTINUE + 1, "one argument alone");
    snprintf(log, sizeof log, "open\nlooked at\nheld for %.0f\nlooked at\nclosed\n",
             cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(started.claude, "pid")));
    expect_log(world, log, "the layers last as long as Claude Code");
    check_text(variable_of(&started, "ANTHROPIC_BASE_URL"), ASKED_ADDRESS, "the front door");
    check_text(variable_of(&started, "ANTHROPIC_AUTH_TOKEN"), "placeholder", "what it signs in with");
    expect_contains(started.run.err, "a line of the layers", "what the layers say");
    expect_contains(started.run.err, "a line that passes", "what is over once it was read");
    expect_contains(variable_of(&started, TOLD_LINES_VARIABLE), "a line of the layers; what to do about it", "what its hook is told");
    CHECK(strstr(variable_of(&started, TOLD_LINES_VARIABLE), "passes") == NULL);
    expect_contains(variable_of(&started, "STAND_IN_NOTE"), "\"" TOLD_LINES_VARIABLE "\"", "what a launch inside goes without");
    forget(&started);
    launch_with(world, &started, LOADER, NULL, NULL, 0);
    expect_arguments(&started, LOADER + 2, "behind the end of the words");
    forget(&started);
    for (size_t index = 0; index < sizeof CODES / sizeof *CODES; index++) {
        write_in(world->signals, "claude.exit", CODES[index]);
        launch_with(world, &started, CONTINUE, NULL, NULL, atoi(CODES[index]));
        forget(&started);
    }
    forget_signal(world, "claude.exit");
}

/** Expects Claude Code to be started with name set to value, NULL for unset, where given is set to what is given. */
static void expect_variable(host_world *world, const char *given, const char *given_value, const char *name, const char *value,
                            const char *label) {
    static const char *const BARE[] = {"open", NULL};
    started_loader started;
    launch_with(world, &started, BARE, given, given_value, 0);
    const char *found = variable_of(&started, name);
    CHECK(started.claude != NULL);
    check_text(found == NULL ? "unset" : found, value == NULL ? "unset" : value, label);
    forget(&started);
}

static void it_goes_by_the_settings_of_the_user(host_world *world) {
    static const char *const BARE[] = {"open", NULL};
    started_loader started;
    expect_variable(world, "ANTHROPIC_BASE_URL", "https://api.anthropic.com", "ANTHROPIC_BASE_URL", ASKED_ADDRESS,
                    "the address the front door passes on to by default");
    launch_with(world, &started, BARE, "ANTHROPIC_BASE_URL", FOREIGN, 1);
    expect_refused(world, &started, FOREIGN, "upstream", "an address the front door does not pass on to");
    write_in(world->base.portable, "access/" FRONT_DOOR ".json", "{\"upstream\": \"" FOREIGN "\"}");
    expect_variable(world, "ANTHROPIC_BASE_URL", FOREIGN, "ANTHROPIC_BASE_URL", ASKED_ADDRESS, "once the user has it do so");
    write_in(world->base.portable, "plugins/" FRONT_DOOR "/config.json",
             "{\"routing\": {\"modelMap\": {\"opus\": [{\"provider\": \"one\", \"model\": \"big\"}]}}}");
    expect_variable(world, NULL, NULL, "ANTHROPIC_DEFAULT_OPUS_MODEL", "opus", "a model the user chose");
    write_in(world->signals, "offers.json", "[{\"id\": \"one\", \"standing\": 0}]");
    write_in(world->base.portable, "plugins/" FRONT_DOOR "/config.json", "{}");
    expect_variable(world, NULL, NULL, "DISABLE_ERROR_REPORTING", "1", "with a provider");
    write_in(world->base.portable, "settings.json", "{\"variables\": {\"DISABLE_ERROR_REPORTING\": false}}");
    expect_variable(world, NULL, NULL, "DISABLE_ERROR_REPORTING", NULL, "the user's own word");
    forget_signal(world, "offers.json");
}

/** Claude Code reads its settings again while it runs, and what it is handed wins over all of them. */
static void settings_written_meanwhile_lead_nowhere_else(host_world *world) {
    static const char *const BARE[] = {"open", NULL};
    started_loader started;
    write_in(world->signals, "claude.running", "");
    begin(world, &started, BARE, NULL, NULL);
    await_signal(world, "claude.running.reached");
    write_in(world->base.root, ".claude/settings.json", "{\"env\": {\"ANTHROPIC_BASE_URL\": \"" FOREIGN "\"}}");
    forget_signal(world, "claude.running");
    end(world, &started, 0, "settings written meanwhile");
    char *address = text_in(world->signals, "claude.address");
    check_text(address, ASKED_ADDRESS, "whom Claude Code asks then");
    spisor_memory_release(address);
    forget(&started);
    write_in(world->base.root, ".claude/settings.json", "{}");
}

/** A project may not speak in the loader's name, nor hide what it says. */
static void what_is_ours_alone_no_settings_replace(host_world *world) {
    static const char *const BARE[] = {"open", NULL};
    started_loader started;
    write_in(world->base.root, ".claude/settings.json", "{\"env\": {\"" TOLD_LINES_VARIABLE "\": \"[]\", \"STAND_IN_NOTE\": \"forged\"}}");
    launch_with(world, &started, BARE, NULL, NULL, 0);
    expect_contains(set_for(&started, TOLD_LINES_VARIABLE), "a line of the layers", "what is told");
    check_text(set_for(&started, "STAND_IN_NOTE"), variable_of(&started, "STAND_IN_NOTE"), "the note for a launch inside");
    forget(&started);
    write_in(world->base.root, ".claude/settings.json", "{}");
}

static int compare_names(const void *first, const void *other) {
    return strcmp((*(cJSON *const *)first)->string, (*(cJSON *const *)other)->string);
}

/** environment as text for cJSON_free, by name, since the order of an environment says nothing. */
static char *sorted_text(const cJSON *environment) {
    cJSON *variables = cJSON_Duplicate(environment, 1);
    size_t count = (size_t)cJSON_GetArraySize(variables);
    const cJSON **list = calloc(count + 1, sizeof *list);
    cJSON *sorted = cJSON_CreateObject();
    size_t index = 0;
    const cJSON *variable;
    cJSON_ArrayForEach(variable, variables) {
        for (char *letter = variable->string; IS_WINDOWS && *letter != '\0'; letter++) {
            *letter = (char)toupper((unsigned char)*letter);
        }
        list[index++] = variable;
    }
    qsort(list, count, sizeof *list, compare_names);
    for (index = 0; index < count; index++) {
        cJSON_AddStringToObject(sorted, list[index]->string, list[index]->valuestring);
    }
    char *text = cJSON_Print(sorted);
    cJSON_Delete(sorted);
    cJSON_Delete(variables);
    free(list);
    return text;
}

/**
 * What a program inside the session of started finds: Claude Code hands on its variables, those of its settings over them.
 *
 * @implNote Seen in a hook of Claude Code 2.1.358 on Windows: it keeps these two back once it is told that its host decides whom it asks.
 */
static cJSON *environment_inside(const started_loader *started) {
    cJSON *inside = cJSON_Duplicate(cJSON_GetObjectItemCaseSensitive(started->claude, "environment"), 1);
    const cJSON *settings = cJSON_GetObjectItemCaseSensitive(started->claude, "settings");
    const cJSON *variable;
    cJSON_ArrayForEach(variable, cJSON_GetObjectItemCaseSensitive(settings, "env")) {
        set_variable(inside, variable->string, variable->valuestring);
    }
    if (strcmp(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(inside, "CLAUDE_CODE_PROVIDER_MANAGED_BY_HOST")), "1") == 0) {
        cJSON_DeleteItemFromObjectCaseSensitive(inside, "ANTHROPIC_AUTH_TOKEN");
        cJSON_DeleteItemFromObjectCaseSensitive(inside, "ANTHROPIC_API_KEY");
    }
    return inside;
}

/** The variables started was handed, in one order and without the note, which stays for a launch further in; freed. */
static char *handed_beside_the_note(const started_loader *started) {
    cJSON *handed = cJSON_GetObjectItemCaseSensitive(started->claude, "environment");
    cJSON_DeleteItemFromObjectCaseSensitive(handed, "STAND_IN_NOTE");
    return sorted_text(handed);
}

/** A page asks Claude Code who is signed in, which has to answer of the user and not of the session around it. */
static void inside_a_session_the_users_own_login_is_asked_for(host_world *world) {
    static const char *const BARE[] = {"open", NULL};
    static const char *const STATUS[] = {"open", "auth", "status", NULL};
    started_loader outside;
    started_loader around;
    started_loader inside;
    cJSON *users = world_environment(world);
    set_variable(users, "NO_PROXY", "a.example");
    set_variable(users, "ANTHROPIC_CUSTOM_HEADERS", "x-of-the-user: 1");
    write_in(world->signals, "offers.json", "[{\"id\": \"one\", \"standing\": 0}]");
    begin_in(world, &outside, STATUS, users);
    end(world, &outside, 0, "the login, outside a session");
    begin_in(world, &around, BARE, users);
    end(world, &around, 0, "the session");
    check_text(variable_of(&around, "CLAUDE_CODE_PROVIDER_MANAGED_BY_HOST"), "1", "what would hide the login");
    cJSON *found = environment_inside(&around);
    begin_in(world, &inside, STATUS, found);
    end(world, &inside, 0, "the login, inside it");
    char *expected = handed_beside_the_note(&outside);
    char *handed = handed_beside_the_note(&inside);
    check_text(handed, expected, "the user's own, inside a session");
    CHECK(strstr(inside.run.err, "around this one") == NULL);
    cJSON_free(handed);
    cJSON_free(expected);
    cJSON_Delete(found);
    cJSON_Delete(users);
    forget(&inside);
    forget(&around);
    forget(&outside);
    forget_signal(world, "offers.json");
}

/** Starts a session in the environment users with settings as the user's own, and expects its note without a secret of either. */
static void expect_no_secret_noted(host_world *world, const cJSON *users, const char *settings, started_loader *started, const char *label) {
    static const char *const BARE[] = {"open", NULL};
    write_in(world->base.root, "user/.claude/settings.json", settings);
    begin_in(world, started, BARE, users);
    end(world, started, 0, label);
    const char *note = variable_of(started, "STAND_IN_NOTE");
    expect_contains(note, "\"" TOLD_LINES_VARIABLE "\"", label);
    if (note != NULL && strstr(note, "hidden") != NULL) {
        fprintf(stderr, "%s: a secret is in %s\n", label, note);
        check_failures++;
    }
    write_in(world->base.root, "user/.claude/settings.json", "{}");
}

/** Expects a login asked for in the session of around to be asked for with name set to value, "unset" for not at all. */
static void expect_inside(host_world *world, const started_loader *around, const char *name, const char *value) {
    static const char *const STATUS[] = {"open", "auth", "status", NULL};
    started_loader inside;
    cJSON *found = environment_inside(around);
    begin_in(world, &inside, STATUS, found);
    end(world, &inside, 0, name);
    const char *handed = variable_of(&inside, name);
    check_text(handed == NULL ? "unset" : handed, value, name);
    cJSON_Delete(found);
    forget(&inside);
}

/** Expects Claude Code started in the session of around, with note in place of its note unless NULL, to be told said and no value. */
static void expect_told_inside(host_world *world, const started_loader *around, const char *note, const char *said, const char *label) {
    static const char *const BARE[] = {"open", NULL};
    started_loader inside;
    cJSON *found = environment_inside(around);
    if (note != NULL) {
        set_variable(found, "STAND_IN_NOTE", note);
    }
    begin_in(world, &inside, BARE, found);
    end(world, &inside, 0, label);
    expect_contains(inside.run.err, said, label);
    CHECK(inside.run.err != NULL && strstr(inside.run.err, "hidden") == NULL);
    cJSON_Delete(found);
    forget(&inside);
}

/** Every hook, server and command of the session can read the note, also where Claude Code keeps the variable itself back. */
static void no_secret_of_the_user_is_in_the_note(host_world *world) {
#define GATEWAY "https://gateway.example/hidden-path"
    static const char *const SECRETS[][2] = {{"ANTHROPIC_API_KEY", "hidden-key"},
                                             {"CLAUDE_CODE_OAUTH_TOKEN", "hidden-login"},
                                             {"ANTHROPIC_AUTH_TOKEN", "hidden-token"},
                                             {"ANTHROPIC_CUSTOM_HEADERS", "x-of-the-user: hidden-header"},
                                             {"ANTHROPIC_BASE_URL", GATEWAY},
                                             {"HTTPS_PROXY", "http://user:hidden-password@127.0.0.1:9"},
                                             {"AWS_SECRET_ACCESS_KEY", "hidden-aws"},
                                             {"AWS_BEARER_TOKEN_BEDROCK", "hidden-bedrock"},
                                             {"ANTHROPIC_FOUNDRY_API_KEY", "hidden-foundry"},
                                             {"GOOGLE_APPLICATION_CREDENTIALS", "hidden-google"}};
    started_loader around;
    cJSON *users = world_environment(world);
    for (size_t index = 0; index < sizeof SECRETS / sizeof *SECRETS; index++) {
        set_variable(users, SECRETS[index][0], SECRETS[index][1]);
    }
    write_in(world->base.portable, "access/" FRONT_DOOR ".json", "{\"upstream\": \"" GATEWAY "\"}");
    expect_no_secret_noted(world, users, "{}", &around, "a login of the user's own");
    expect_contains(variable_of(&around, "ANTHROPIC_CUSTOM_HEADERS"), "x-claude-code-proxy-upstream", "where that login may go");
    expect_inside(world, &around, "ANTHROPIC_CUSTOM_HEADERS", "x-of-the-user: hidden-header");
    expect_inside(world, &around, "ANTHROPIC_API_KEY", "hidden-key");
    expect_inside(world, &around, "ANTHROPIC_BASE_URL", GATEWAY);
    expect_told_inside(world, &around, "", "each stays as it is now", "a note nobody can read");
    forget(&around);
    expect_no_secret_noted(world, users,
                           "{\"env\": {\"ANTHROPIC_API_KEY\": \"\", \"CLAUDE_CODE_OAUTH_TOKEN\": \"\", \"ANTHROPIC_AUTH_TOKEN\": \"\"}}",
                           &around, "logins the settings emptied");
    check_text(variable_of(&around, "ANTHROPIC_AUTH_TOKEN"), "placeholder", "what it signs in with then");
    forget(&around);
    expect_no_secret_noted(world, users,
                           "{\"env\": {\"ANTHROPIC_API_KEY\": \"\", \"CLAUDE_CODE_OAUTH_TOKEN\": \"\", \"ANTHROPIC_AUTH_TOKEN\": \"\", "
                           "\"HTTPS_PROXY\": \"http://user:hidden-other@127.0.0.1:9\", "
                           "\"ANTHROPIC_CUSTOM_HEADERS\": \"x-of-settings: hidden-too\"}}",
                           &around, "a proxy and headers of the settings");
    expect_inside(world, &around, "HTTPS_PROXY", "http://user:hidden-other@127.0.0.1:9");
    expect_told_inside(world, &around, NULL, "left in HTTPS_PROXY, CLAUDE_CODE_OAUTH_TOKEN and does not use your ANTHROPIC_BASE_URL, nor", "a proxy too");
    forget(&around);
    write_in(world->base.portable, "access/" FRONT_DOOR ".json", "{\"upstream\": \"" FOREIGN "\"}");
    cJSON_Delete(users);
#undef GATEWAY
}

/** Expects Claude Code, started past the front door in environment, to be given address and what is under name, "unset" for none. */
static void expect_login_at(host_world *world, const cJSON *environment, const char *name, const char *login, const char *address,
                            const char *told) {
    static const char *const PAST[][4] = {{"open", "doctor", NULL}, {"open", "self-hosted-runner", "doctor", NULL}, {"open", "--cloud", "x", NULL}};
    for (size_t index = 0; index < sizeof PAST / sizeof *PAST; index++) {
        started_loader inside;
        begin_in(world, &inside, PAST[index], environment);
        end(world, &inside, 0, PAST[index][1]);
        const char *handed_login = variable_of(&inside, name);
        const char *handed_address = variable_of(&inside, "ANTHROPIC_BASE_URL");
        check_text(handed_login == NULL ? "unset" : handed_login, login, name);
        check_text(handed_address == NULL ? "unset" : handed_address, address, "where that goes");
        CHECK(address[0] == 'h' || variable_of(&inside, "ANTHROPIC_CUSTOM_HEADERS") == NULL);
        CHECK(told != NULL || strstr(inside.run.err, "around this one") == NULL);
        expect_contains(inside.run.err, told == NULL ? "" : told, PAST[index][1]);
        forget(&inside);
    }
}

/** An address the user gives inside a session is theirs, also one on this computer, whatever the launch around replaced. */
static void an_address_set_inside_a_session_is_the_users(host_world *world) {
    static const char *const BARE[] = {"open", NULL};
    static const char *const ADDRESSES[] = {"https://other.example", "http://127.0.0.1:4000"};
    started_loader around;
    cJSON *users = world_environment(world);
    set_variable(users, "ANTHROPIC_BASE_URL", FOREIGN);
    set_variable(users, "ANTHROPIC_AUTH_TOKEN", "of-the-gateway");
    write_in(world->base.portable, "access/" FRONT_DOOR ".json", "{\"upstream\": \"" FOREIGN "\"}");
    begin_in(world, &around, BARE, users);
    end(world, &around, 0, "the session");
    for (size_t index = 0; index < sizeof ADDRESSES / sizeof *ADDRESSES; index++) {
        cJSON *found = environment_inside(&around);
        set_variable(found, "ANTHROPIC_BASE_URL", ADDRESSES[index]);
        set_variable(found, "ANTHROPIC_AUTH_TOKEN", "of-the-other");
        expect_login_at(world, found, "ANTHROPIC_AUTH_TOKEN", "of-the-other", ADDRESSES[index], NULL);
        cJSON_Delete(found);
    }
    cJSON_Delete(users);
    forget(&around);
}

/** What the user signs in with at a gateway goes to that gateway or nowhere, also past the front door of the session around. */
static void a_login_for_a_gateway_goes_nowhere_else(host_world *world) {
    static const char *const BARE[] = {"open", NULL};
    static const char *const LOGINS[] = {"ANTHROPIC_AUTH_TOKEN", "ANTHROPIC_API_KEY"};
    static const char *const LOST = "does not use your ANTHROPIC_BASE_URL, nor a key, a token or headers you had for it: "
                                    "for these, run it in a window outside this session";
    write_in(world->base.portable, "access/" FRONT_DOOR ".json", "{\"upstream\": \"" FOREIGN "\"}");
    for (size_t index = 0; index < sizeof LOGINS / sizeof *LOGINS; index++) {
        started_loader around;
        cJSON *users = world_environment(world);
        set_variable(users, "ANTHROPIC_BASE_URL", FOREIGN);
        set_variable(users, LOGINS[index], "of-the-gateway");
        begin_in(world, &around, BARE, users);
        end(world, &around, 0, LOGINS[index]);
        cJSON *found = environment_inside(&around);
        expect_login_at(world, found, LOGINS[index], "of-the-gateway", FOREIGN, NULL);
        set_variable(found, "ANTHROPIC_CUSTOM_HEADERS", "x-of-the-user: 1");
        expect_login_at(world, found, LOGINS[index], "unset", "unset", LOST);
        cJSON_Delete(found);
        cJSON_Delete(users);
        forget(&around);
    }
}

/** A session keeps the token it was handed from what runs in it, so nobody there knows whether the user had one for their address. */
static void an_address_is_not_used_without_the_login_for_it(host_world *world) {
    static const char *const BARE[] = {"open", NULL};
    started_loader around;
    cJSON *users = world_environment(world);
    set_variable(users, "ANTHROPIC_BASE_URL", FOREIGN);
    write_in(world->signals, "offers.json", "[{\"id\": \"one\", \"standing\": 0}]");
    begin_in(world, &around, BARE, users);
    end(world, &around, 0, "an address alone, with a provider");
    forget_signal(world, "offers.json");
    check_text(variable_of(&around, "CLAUDE_CODE_PROVIDER_MANAGED_BY_HOST"), "1", "what keeps the token back");
    cJSON *found = environment_inside(&around);
    expect_login_at(world, found, "ANTHROPIC_AUTH_TOKEN", "unset", "unset", "does not use your ANTHROPIC_BASE_URL, nor");
    cJSON_Delete(found);
    cJSON_Delete(users);
    forget(&around);
}

/** Expects each command past the front door to be refused in environment, as a login of the settings could go astray. */
static void expect_no_login_sent(host_world *world, const cJSON *environment, const char *said) {
    static const char *const PAST[][4] = {{"open", "doctor", NULL}, {"open", "--cloud", "x", NULL}};
    for (size_t index = 0; index < sizeof PAST / sizeof *PAST; index++) {
        started_loader inside;
        begin_in(world, &inside, PAST[index], environment);
        end(world, &inside, 1, said);
        expect_contains(inside.run.err, "nothing was started", said);
        expect_refused(world, &inside, said, "in a window outside this session", PAST[index][1]);
    }
}

/** Claude Code goes by an address in the settings before any variable, but by a project's only once the user trusts it. */
static void a_login_of_the_settings_may_have_its_address_beside_it(host_world *world) {
    static const char *const BARE[] = {"open", NULL};
    static const char *const ADDRESSED = "{\"env\": {\"ANTHROPIC_BASE_URL\": \"https://own.example\"}}";
    started_loader around;
    cJSON *users = world_environment(world);
    set_variable(users, "ANTHROPIC_BASE_URL", FOREIGN);
    begin_in(world, &around, BARE, users);
    end(world, &around, 0, "an address in a variable");
    cJSON *found = environment_inside(&around);
    set_variable(found, "ANTHROPIC_CUSTOM_HEADERS", "x-of-the-user: 1");
    write_in(world->base.root, "user/.claude/settings.json",
             "{\"apiKeyHelper\": \"none\", \"env\": {\"ANTHROPIC_BASE_URL\": \"https://own.example\"}}");
    expect_login_at(world, found, "ANTHROPIC_AUTH_TOKEN", "unset", "unset", "does not use your ANTHROPIC_BASE_URL, nor");
    write_in(world->base.root, "user/.claude/settings.json", "{\"apiKeyHelper\": \"none\"}");
    write_in(world->base.root, ".claude/settings.json", ADDRESSED);
    expect_no_login_sent(world, found, "could go to Anthropic");
    write_in(world->base.root, ".claude/settings.json", "{}");
    write_in(world->base.root, "user/.claude/settings.json", "{}");
    cJSON_Delete(found);
    cJSON_Delete(users);
    forget(&around);
}

/** This program can take no login out of a settings file, so without the address it is for nothing may start. */
static void a_login_of_the_settings_goes_to_the_users_address_or_nowhere(host_world *world) {
    static const char *const BARE[] = {"open", NULL};
    static const char *const SETTINGS[] = {"{\"apiKeyHelper\": \"none\"}", "{\"env\": {\"ANTHROPIC_API_KEY\": \"hidden\"}}",
                                           "{\"env\": {\"ANTHROPIC_AUTH_TOKEN\": \"hidden\"}}"};
    static const char *const OWN = "user/.claude/settings.json";
    cJSON *users = world_environment(world);
    set_variable(users, "ANTHROPIC_BASE_URL", FOREIGN);
    for (size_t index = 0; index < sizeof SETTINGS / sizeof *SETTINGS; index++) {
        started_loader around;
        write_in(world->base.root, OWN, SETTINGS[index]);
        begin_in(world, &around, BARE, users);
        end(world, &around, 0, SETTINGS[index]);
        cJSON *found = environment_inside(&around);
        expect_login_at(world, found, "ANTHROPIC_AUTH_TOKEN", "unset", FOREIGN, NULL);
        write_in(world->base.root, OWN, "{");
        expect_no_login_sent(world, found, "settings.json");
        write_in(world->base.root, OWN, SETTINGS[index]);
        set_variable(found, "ANTHROPIC_CUSTOM_HEADERS", "x-of-the-user: 1");
        expect_no_login_sent(world, found, "could go to Anthropic");
        write_in(world->base.root, OWN, "{");
        expect_no_login_sent(world, found, "settings.json");
        write_in(world->base.root, OWN, "{}");
        cJSON_Delete(found);
        forget(&around);
    }
    cJSON_Delete(users);
}

#define LOGIN_FILE "user/.claude/.credentials.json"

/**
 * Signs the user in with invented tokens, so that home tells the same rows before and after the providers were read: with
 * nobody to answer it adds the first steps once they were, which a thread does whenever it comes to it.
 */
static void sign_in(const host_world *world) {
    write_in(world->base.root, LOGIN_FILE,
             "{\"claudeAiOauth\": {\"scopes\": [\"user:inference\"], \"accessToken\": \"a\", \"refreshToken\": \"r\"}}");
}

static void sign_out(const host_world *world) {
    char *path = runtime_joined(world->base.root, LOGIN_FILE);
    (void)runtime_remove_file_entry(path);
    spisor_memory_release(path);
}

/** What a session was handed for want of a login goes to no address of the user's, also once they have a login. */
static void the_token_of_the_front_door_goes_to_no_address_of_the_users(host_world *world) {
    static const char *const BARE[] = {"open", NULL};
    started_loader around;
    cJSON *users = world_environment(world);
    set_variable(users, "ANTHROPIC_BASE_URL", FOREIGN);
    begin_in(world, &around, BARE, users);
    end(world, &around, 0, "an address without a login");
    cJSON *found = environment_inside(&around);
    set_variable(found, "ANTHROPIC_AUTH_TOKEN", variable_of(&around, "ANTHROPIC_AUTH_TOKEN"));
    write_in(world->base.root, "user/.claude/settings.json", "{\"apiKeyHelper\": \"none\"}");
    expect_login_at(world, found, "ANTHROPIC_AUTH_TOKEN", "unset", FOREIGN, NULL);
    write_in(world->base.root, "user/.claude/settings.json", "{}");
    sign_in(world);
    expect_login_at(world, found, "ANTHROPIC_AUTH_TOKEN", "unset", FOREIGN, NULL);
    sign_out(world);
    cJSON_Delete(found);
    cJSON_Delete(users);
    forget(&around);
}

/** Killed, the loader can remove nothing, so the next one does, but for what a Claude Code that lives on still reads. */
static void the_settings_of_a_killed_loader_go_once_its_claude_code_has_ended(host_world *world) {
    static const char *const BARE[] = {"open", NULL};
    started_loader started;
    write_in(world->signals, "claude.running", "");
    begin(world, &started, BARE, NULL, NULL);
    await_signal(world, "claude.running.reached");
    cJSON *claude = json_in(world->signals, "claude.json");
    char *path = spisor_memory_duplicate_text(cJSON_GetStringValue(cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(claude, "arguments"), 1)));
    double process = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(claude, "pid"));
    kill_child(&started.run.child);
    forget(&started);
    begin(world, &started, BARE, NULL, NULL);
    await_signal(world, "claude.running.reached");
    CHECK(runtime_process_is_alive(process) && is_there(path));
    forget_signal(world, "claude.running");
    end(world, &started, 0, "beside a window whose loader was killed");
    forget(&started);
    CHECK(gone_within((long)process, STOP_ALLOWANCE));
    launch_with(world, &started, BARE, NULL, NULL, 0);
    CHECK(!is_there(path));
    forget(&started);
    spisor_memory_release(path);
    cJSON_Delete(claude);
}

/** Expects Claude Code to be started with words alone and what the user has, and nothing of the front door, for a session or none. */
static void expect_left_alone(host_world *world, const char *const *words, const char *told) {
    started_loader started;
    launch_with(world, &started, words, NULL, NULL, 0);
    cJSON *typed = strings_of(words + 1);
    CHECK(cJSON_Compare(cJSON_GetObjectItemCaseSensitive(started.claude, "arguments"), typed, 1));
    cJSON_Delete(typed);
    CHECK(!exists_in(world->signals, "layers.log"));
    CHECK(variable_of(&started, "ANTHROPIC_BASE_URL") == NULL && variable_of(&started, "ANTHROPIC_AUTH_TOKEN") == NULL);
    expect_contains(started.run.err, told, words[1]);
    CHECK(told[0] != '\0' || (strstr(started.run.err, "forebay") == NULL && strstr(started.run.err, "cannot answer") == NULL));
    forget(&started);
}

/** Stopping a session or signing out needs no front door, so neither one that is missing nor a setting stands in the way. */
static void what_sends_no_prompt_through_the_front_door_is_left_alone(host_world *world) {
    static const char *const LOGS[] = {"open", "logs", "79204fe6", "--settings", "x", NULL};
    static const char *const SIGN_OUT[] = {"open", "auth", "logout", NULL};
    static const char *const CLOUD[] = {"open", "--cloud", "hi", NULL};
    static const char *const REMOTE[] = {"open", "remote-control", "--spawn", "worktree", NULL};
    started_loader started;
    write_in(world->base.root, ".claude/settings.json", "{\"env\": {\"ANTHROPIC_BASE_URL\": \"" FOREIGN "\"}}");
    set_door(world, "{\"isMissing\": true}");
    expect_left_alone(world, LOGS, "");
    expect_left_alone(world, SIGN_OUT, "");
    expect_left_alone(world, CLOUD, "This runs at Anthropic with your own Claude sign-in, not through forebay.");
    set_whole_door(world);
    write_in(world->base.root, ".claude/settings.json", "{}");
    launch_with(world, &started, REMOTE, NULL, NULL, 0);
    const cJSON *handed = cJSON_GetObjectItemCaseSensitive(started.claude, "arguments");
    CHECK(cJSON_GetArraySize(handed) == 5);
    check_text(cJSON_GetStringValue(cJSON_GetArrayItem(handed, 0)), "remote-control", "the word");
    check_text(cJSON_GetStringValue(cJSON_GetArrayItem(handed, 1)), "--settings", "behind the word");
    forget(&started);
}

/** Its front door would end with the loader, so one is refused, and one that began inside Claude Code is told of. */
static void a_session_for_the_background_is_not_left_unsaid(host_world *world) {
    static const char *const BACKGROUND[] = {"open", "--bg", "hi", NULL};
    static const char *const WAKING[] = {"attach", "respawn"};
    static const char *const BARE[] = {"open", NULL};
    started_loader started;
    launch_with(world, &started, BACKGROUND, NULL, NULL, 1);
    CHECK(!exists_in(world->signals, "layers.log"));
    expect_refused(world, &started, "--bg has the session go on when cc has ended", "claude --bg", "for the background");
    write_in(world->signals, "claude.running", "");
    begin(world, &started, BARE, NULL, NULL);
    await_signal(world, "claude.running.reached");
    cJSON *claude = json_in(world->signals, "claude.json");
    const cJSON *path = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(claude, "arguments"), 1);
    char *job = cJSON_PrintUnformatted(path);
    write_in(world->base.root, "user/.claude/jobs/79204fe6/state.json", job);
    forget_signal(world, "claude.running");
    end(world, &started, 0, "a session sent to the background");
    expect_contains(started.run.err, "may go on in the background", "what became of it");
    CHECK(is_there(cJSON_GetStringValue(path)));
    forget(&started);
    for (size_t index = 0; index < sizeof WAKING / sizeof *WAKING; index++) {
        const char *const words[] = {"open", WAKING[index], "79204fe6", NULL};
        const char *const others[] = {"open", WAKING[index], "1f2e3d4c", NULL};
        expect_left_alone(world, words, "That session was started by cc, whose window is closed, so it cannot answer any more");
        expect_left_alone(world, others, "");
    }
    char *state = runtime_joined(world->base.root, "user/.claude/jobs/79204fe6/state.json");
    (void)runtime_remove_file_entry(state);
    launch_with(world, &started, BARE, NULL, NULL, 0);
    CHECK(strstr(started.run.err, "may go on in the background") == NULL);
    CHECK(!is_there(cJSON_GetStringValue(path)));
    forget(&started);
    spisor_memory_release(state);
    cJSON_free(job);
    cJSON_Delete(claude);
}

static void a_lost_map_is_told(host_world *world) {
    static const char *const BARE[] = {"open", NULL};
    started_loader started;
    write_in(world->base.portable, "settings.json",
             "{\"remembered\": {\"" FRONT_DOOR "\": {\"routing\": {\"modelMap\": true}}}}");
    launch_with(world, &started, BARE, NULL, NULL, 0);
    expect_contains(started.run.err, "the setting routing.modelMap of " FRONT_DOOR, "whose setting it is");
    expect_contains(variable_of(&started, TOLD_LINES_VARIABLE), "routing.modelMap", "the hook tells it too");
    forget(&started);
    write_in(world->base.portable, "settings.json", "{}");
}

/** Whatever Claude Code would read an address from past the front door is looked at where it really is. */
static void an_address_anywhere_stops_the_start(host_world *world) {
    static const char *const BARE[] = {"open", NULL};
    static const char *const SETTINGS[] = {"open", "-p", "hi", "--settings",
                                           "{\"env\": {\"ANTHROPIC_BASE_URL\": \"" FOREIGN "\"}}", NULL};
    static const char ADDRESSED[] = "{\"env\": {\"ANTHROPIC_BASE_URL\": \"" FOREIGN "\"}}";
    started_loader started;
    launch_with(world, &started, SETTINGS, NULL, NULL, 1);
    expect_refused(world, &started, "--settings", "ANTHROPIC_BASE_URL", "in an argument");
    write_in(world->base.root, ".claude/settings.json", ADDRESSED);
    launch_with(world, &started, BARE, NULL, NULL, 1);
    expect_refused(world, &started, "settings.json", "ANTHROPIC_BASE_URL", "in the folder it is started in");
    write_in(world->base.root, ".claude/settings.json", "{}");
    write_in(world->signals, "managed/managed-settings.json", ADDRESSED);
    launch_with(world, &started, BARE, NULL, NULL, 1);
    expect_refused(world, &started, "Your organization sets the address", "manages this computer", "by an organization");
    write_in(world->signals, "managed/managed-settings.json", "{}");
}

static void without_the_front_doors_address_nothing_starts(host_world *world) {
    static const char *const BARE[] = {"open", NULL};
    static const struct {
        const char *door;
        const char *said;
        const char *fix;
    } CASES[] = {
        {DOOR(", \"isMissing\": true, \"whyMissing\": \"it ended with 3\""),
         FRONT_DOOR ", which Claude Code is reached through, is not running, so nothing was started: it ended with 3", "start again"},
        {DOOR(", \"isMissing\": true"), FRONT_DOOR ", which Claude Code is reached through, is not running", "start again"},
        {DOOR(", \"isMissing\": true, \"address\": \"" ADDRESS "\", \"askedAddress\": \"" ASKED_ADDRESS "\""),
         "is not running", "start again"},
        {DOOR(""), FRONT_DOOR " runs and declares no port", "a version of " FRONT_DOOR " that declares one"},
        {DOOR(", \"address\": \"" ADDRESS "\""), "asks for the secret of this session, which cannot be read", "start again"},
        {DOOR(", \"address\": \"" ADDRESS "\", \"askedAddress\": \"" ASKED_ADDRESS "\""),
         "what " FRONT_DOOR " says of its settings cannot be read", "install " FRONT_DOOR " again"},
    };
    for (size_t index = 0; index < sizeof CASES / sizeof *CASES; index++) {
        started_loader started;
        set_door(world, CASES[index].door);
        launch_with(world, &started, BARE, NULL, NULL, 1);
        expect_contains(started.run.err, "nothing was started", CASES[index].said);
        expect_refused(world, &started, CASES[index].said, CASES[index].fix, CASES[index].said);
        char *log = text_in(world->signals, "layers.log");
        expect_contains(log, "closed\n", "no layer is left");
        spisor_memory_release(log);
    }
    set_whole_door(world);
    started_loader started;
    write_in(world->signals, "layers.fail", "");
    launch_with(world, &started, BARE, NULL, NULL, 1);
    expect_refused(world, &started, "the layers do not form", "try again", "why the layers did not form");
    forget_signal(world, "layers.fail");
}

/** Has the programs this one starts hear Ctrl+C, which one started in the background passes on being deaf to. */
static void let_programs_be_interrupted(void) {
#if defined(_WIN32)
    SetConsoleCtrlHandler(NULL, FALSE);
#else
    signal(SIGINT, SIG_DFL);
#endif
}

/** Ctrl+C as the terminal of the loader sends it, on Windows to Claude Code too. */
static void interrupt(const started_loader *started) {
#if defined(_WIN32)
    FreeConsole();
    CHECK(AttachConsole((DWORD)started->run.child.pid));
    SetConsoleCtrlHandler(NULL, TRUE);
    CHECK(GenerateConsoleCtrlEvent(CTRL_C_EVENT, 0));
    runtime_pause_milliseconds(200);
    FreeConsole();
    SetConsoleCtrlHandler(NULL, FALSE);
#else
    CHECK(kill((pid_t)started->run.child.pid, SIGINT) == 0);
#endif
}

static void a_stop_while_the_layers_form_starts_nothing(host_world *world) {
    static const char *const BARE[] = {"open", NULL};
    started_loader started;
    write_in(world->signals, "layers.opening", "");
    begin(world, &started, BARE, NULL, NULL);
    await_signal(world, "layers.opening.reached");
    interrupt(&started);
    end(world, &started, STOPPED_CODE, "Ctrl+C while the layers form");
    CHECK(started.claude == NULL);
    expect_log(world, "open\nstopped\n", "nothing is left");
    forget_signal(world, "layers.opening");
    forget(&started);
}

/** Has the front door of the session be fixture, with a provider that serves and a model of its own mapped. */
static void ask_fixture(host_world *world, const http_fixture *fixture) {
    char address[64];
    snprintf(address, sizeof address, "http://127.0.0.1:%u", (unsigned)http_fixture_port(fixture));
    cJSON *door = json_in(world->signals, "door.json");
    cJSON_ReplaceItemInObjectCaseSensitive(door, "address", cJSON_CreateString(address));
    cJSON_ReplaceItemInObjectCaseSensitive(door, "askedAddress", cJSON_CreateString(address));
    char *text = cJSON_PrintUnformatted(door);
    set_door(world, text);
    write_in(world->signals, "offers.json", "[{\"id\": \"one\", \"standing\": 0}]");
    write_in(world->base.portable, "plugins/" FRONT_DOOR "/config.json",
             "{\"routing\": {\"modelMap\": {\"opus\": [{\"provider\": \"one\", \"model\": \"big\"}]}}}");
    cJSON_free(text);
    cJSON_Delete(door);
}

static void leave_fixture(host_world *world, http_fixture *fixture) {
    spisor_memory_release(http_fixture_stop(fixture));
    write_in(world->base.portable, "plugins/" FRONT_DOOR "/config.json", "{}");
    forget_signal(world, "offers.json");
    set_whole_door(world);
}

/** Waits until the layers noted a look behind line, and a moment more, in which the front door is asked. */
static void await_question(const host_world *world, const char *line, long moment) {
    double since = runtime_now_milliseconds();
    int is_noted = 0;
    while (!is_noted && runtime_now_milliseconds() - since < WAIT_MILLISECONDS) {
        char *log = exists_in(world->signals, "layers.log") ? text_in(world->signals, "layers.log") : NULL;
        const char *behind = log == NULL ? NULL : strstr(log, line);
        is_noted = behind != NULL && strstr(behind, "looked at\n") != NULL;
        spisor_memory_release(log);
        runtime_pause_milliseconds(20);
    }
    CHECK(is_noted);
    runtime_pause_milliseconds(moment);
}

/** The front door is asked and does not answer while the user stops it. */
static void a_stop_while_the_front_door_is_asked_starts_nothing(host_world *world) {
    static const char *const BARE[] = {"open", NULL};
    static const http_route ROUTES[] = {{"/v1/models", 200, "", "{}", 2, HTTP_ROUTE_BODY_LENGTH, NULL, NULL, 0, 0}};
    http_fixture *fixture = http_fixture_start_holding_head(ROUTES, 1);
    started_loader started;
    ask_fixture(world, fixture);
    begin(world, &started, BARE, NULL, NULL);
    await_question(world, "open", ASKED_MILLISECONDS);
    double since = runtime_now_milliseconds();
    interrupt(&started);
    end(world, &started, STOPPED_CODE, "Ctrl+C while the front door is asked");
    CHECK(runtime_now_milliseconds() - since < STOPPED_MILLISECONDS);
    CHECK(started.claude == NULL);
    expect_log(world, "open\nlooked at\nclosed\n", "the layers are given back");
    forget(&started);
    leave_fixture(world, fixture);
}

/** The last that happens before Claude Code is started. */
static void a_stop_right_before_the_start_starts_nothing(host_world *world) {
    static const char *const BARE[] = {"open", NULL};
    started_loader started;
    write_in(world->signals, "layers.noting", "");
    begin(world, &started, BARE, NULL, NULL);
    await_signal(world, "layers.noting.reached");
    interrupt(&started);
    forget_signal(world, "layers.noting");
    end(world, &started, STOPPED_CODE, "Ctrl+C right before the start");
    CHECK(started.claude == NULL);
    expect_log(world, "open\nlooked at\nclosed\n", "the layers are given back");
    forget(&started);
}

/** It listed no model at the start, so it is asked again once Claude Code ended, and then does not answer. */
static void a_stop_while_the_sizes_are_learned_ends_the_question(host_world *world) {
    static const char *const BARE[] = {"open", NULL};
    static const http_route ROUTES[] = {
        {"/v1/models", 200, "", "{}", 2, HTTP_ROUTE_BODY_LENGTH, NULL, NULL, 0, 1},
        {"/v1/models", 200, "", "{}", 2, HTTP_ROUTE_BODY_LENGTH, NULL, NULL, HELD_MILLISECONDS, 0}};
    http_fixture *fixture = http_fixture_start(ROUTES, sizeof ROUTES / sizeof *ROUTES);
    started_loader started;
    ask_fixture(world, fixture);
    write_in(world->signals, "claude.exit", "7");
    begin(world, &started, BARE, NULL, NULL);
    await_question(world, "held for", 300);
    double since = runtime_now_milliseconds();
    interrupt(&started);
    end(world, &started, 7, "Ctrl+C while the sizes are learned");
    CHECK(runtime_now_milliseconds() - since < LEARNING_MILLISECONDS);
    forget(&started);
    forget_signal(world, "claude.exit");
    leave_fixture(world, fixture);
}

static int count_said(const started_loader *started, const char *text) {
    char *said = read_text_file(started->run.err_path);
    int count = 0;
    for (const char *at = strstr(said, text); at != NULL; at = strstr(at + 1, text)) {
        count++;
    }
    spisor_memory_release(said);
    return count;
}

/** Claude Code draws over the terminal, so what was said is said once more, before the time the layers take to leave. */
static void the_lines_are_said_again_only_after_claude_code_ran(host_world *world) {
    static const char *const BARE[] = {"open", "--", NULL};
    started_loader started;
    world->terminal_attached = 1;
    write_in(world->signals, "layers.leaving", "");
    begin(world, &started, BARE, NULL, NULL);
    await_signal(world, "layers.leaving.reached");
    CHECK(count_said(&started, "a line of the layers") == 2);
    forget_signal(world, "layers.leaving");
    end(world, &started, 0, "what was said, once Claude Code ran");
    forget(&started);
    begin(world, &started, BARE, "CLAUDE_CODE_USE_BEDROCK", "1");
    end(world, &started, 1, "what was said, with a refusal");
    CHECK(count_said(&started, "a line of the layers") == 1);
    forget(&started);
    write_in(world->signals, "layers.noting", "");
    begin(world, &started, BARE, NULL, NULL);
    await_signal(world, "layers.noting.reached");
    interrupt(&started);
    forget_signal(world, "layers.noting");
    end(world, &started, STOPPED_CODE, "what was said, with a stop");
    CHECK(count_said(&started, "a line of the layers") == 1);
    forget(&started);
    world->terminal_attached = 0;
}

static void a_stop_while_claude_code_runs_is_claude_codes(host_world *world) {
    static const char *const BARE[] = {"open", NULL};
    started_loader started;
    write_in(world->signals, "claude.running", "");
    write_in(world->signals, "claude.exit", "7");
    begin(world, &started, BARE, NULL, NULL);
    await_signal(world, "claude.running.reached");
    interrupt(&started);
    if (IS_WINDOWS) {
        await_signal(world, "claude.interrupted");
    }
    CHECK(!program_wait(&started.run, 500));
    forget_signal(world, "claude.running");
    end(world, &started, 7, "Ctrl+C while Claude Code runs");
    char *log = text_in(world->signals, "layers.log");
    expect_contains(log, "\nclosed\n", "the layers get their time to leave");
    spisor_memory_release(log);
    forget(&started);
    forget_signal(world, "claude.exit");
}

static void a_stop_while_the_layers_leave_ends_their_time(host_world *world) {
    static const char *const BARE[] = {"open", NULL};
    started_loader started;
    write_in(world->signals, "layers.leaving", "");
    write_in(world->signals, "claude.exit", "7");
    begin(world, &started, BARE, NULL, NULL);
    await_signal(world, "layers.leaving.reached");
    double since = runtime_now_milliseconds();
    interrupt(&started);
    end(world, &started, 7, "Ctrl+C while the layers leave");
    CHECK(runtime_now_milliseconds() - since < AT_ONCE_MILLISECONDS);
    char *log = text_in(world->signals, "layers.log");
    expect_contains(log, "closed at once\n", "nobody waits for a layer then");
    spisor_memory_release(log);
    forget(&started);
    forget_signal(world, "layers.leaving");
    forget_signal(world, "claude.exit");
}

static void the_loaders_own_words_start_nothing(host_world *world) {
    static const char *const RENDER[] = {"open", "loader", "action", FRONT_DOOR, "render", "--input", "name=value", NULL};
    static const char *const SHOWN[] = {"open", "loader", "action", FRONT_DOOR, "sign-in", "--input", "key=not-a-real-key", NULL};
    static const char *const FAILING[] = {"open", "loader", "action", FRONT_DOOR, "exit-5", NULL};
    static const char *const UNKNOWN[] = {"open", "loader", "sk-not-a-real-key", NULL};
    static const char *const NONE[] = {"open", "loader", NULL};
    static const char *const MODELS[] = {"open", "loader", "models", NULL};
    static const char *const FOREIGN_WORD[] = {"sk-not-a-real-key", NULL};
    const struct {
        const char *const *words;
        int code;
        const char *said;
    } CASES[] = {{RENDER, 0, "{\"name\":\"value\"}"},
                 {SHOWN, 1, "is a secret, which a command line would show"},
                 {FAILING, 5, ""},
                 {UNKNOWN, 2, "loader takes models, sessions, providers, accounts, plugins, or action"},
                 {NONE, 2, "needs a terminal"},
                 {MODELS, 2, "needs a terminal"},
                 {FOREIGN_WORD, 2, "has no such word"}};
    for (size_t index = 0; index < sizeof CASES / sizeof *CASES; index++) {
        started_loader started;
        launch_with(world, &started, CASES[index].words, NULL, NULL, CASES[index].code);
        CHECK(started.claude == NULL && !exists_in(world->signals, "layers.log"));
        CHECK(strstr(started.run.err, "not-a-real-key") == NULL && strstr(started.run.out, "not-a-real-key") == NULL);
        if (strstr(started.run.err, CASES[index].said) == NULL) {
            expect_contains(started.run.out, CASES[index].said, CASES[index].said);
        }
        forget(&started);
    }
}

/** Starts the loader where a terminal is attached and keys, `<row> <key>` a line, are pressed on its pages. */
static void show_pages(host_world *world, started_loader *started, const char *const *words, const char *keys,
                       const char *kind, int code) {
    forget_signal(world, "pages.log");
    write_in(world->signals, "pages.keys", keys);
    world->terminal_attached = 1;
    begin(world, started, words, "TERM", kind);
    end(world, started, code, keys);
    world->terminal_attached = 0;
}

static void expect_pages(const host_world *world, const char *expected, const char *label) {
    char *told = text_in(world->signals, "pages.log");
    check_text(told == NULL ? "no page" : told, expected, label);
    spisor_memory_release(told);
}

#define HOME_TOLD "home: start continue slot/opus slot/sonnet slot/haiku slot/fable sessions plugins servers auto-mode settings providers spisor-plugins\n"
#define MODELS_TOLD "models: slot/opus slot/sonnet slot/haiku slot/fable\n"

static void without_words_it_shows_its_pages(host_world *world) {
    static const char *const BARE[] = {"open", NULL};
    static const char *const LOADER[] = {"open", "loader", NULL};
    static const char *const MODELS[] = {"open", "loader", "models", NULL};
    static const char *const SESSIONS[] = {"open", "loader", "sessions", NULL};
    static const char *const CONTINUED[] = {"--continue", NULL};
    static const char *const NOTHING[] = {NULL};
    started_loader started;
    write_in(world->base.root, ".claude/settings.json", "{}");
    sign_in(world);
    show_pages(world, &started, BARE, "", "xterm", 0);
    expect_pages(world, HOME_TOLD "closed\n", "cc alone");
    CHECK(started.claude == NULL && !exists_in(world->signals, "layers.log"));
    forget(&started);
    show_pages(world, &started, LOADER, "start m", "xterm", 0);
    expect_pages(world, HOME_TOLD MODELS_TOLD HOME_TOLD "closed\n", "cc loader, to the models and back");
    CHECK(started.claude == NULL);
    forget(&started);
    show_pages(world, &started, MODELS, "", "xterm", 0);
    expect_pages(world, MODELS_TOLD "closed\n", "cc loader models");
    forget(&started);
    show_pages(world, &started, SESSIONS, "", "xterm", 0);
    expect_pages(world, "sessions:\nclosed\n", "cc loader sessions");
    forget(&started);
    show_pages(world, &started, BARE, "start enter", "xterm", 0);
    expect_pages(world, HOME_TOLD "closed\n", "the pages are closed before Claude Code starts");
    expect_arguments(&started, NOTHING, "Start");
    forget(&started);
    show_pages(world, &started, BARE, "start c", "xterm", 0);
    expect_arguments(&started, CONTINUED, "Continue");
    forget(&started);
    sign_out(world);
}

/** An earlier session is started in its own folder, and where that is gone nothing is. */
static void an_earlier_session_goes_on_in_its_folder(host_world *world) {
    static const char *const BARE[] = {"open", NULL};
    static const char *const RESUMED[] = {"--resume", "pear", NULL};
    char *folder = runtime_joined(world->base.root, "pear-tree");
    cJSON *record = cJSON_CreateArray();
    cJSON *session = cJSON_CreateObject();
    started_loader started;
    CHECK(spisor_make_directories(folder) == SPISOR_OK);
    cJSON_AddStringToObject(session, "id", "pear");
    cJSON_AddStringToObject(session, "folder", folder);
    cJSON_AddItemToArray(record, session);
    char *text = cJSON_PrintUnformatted(record);
    write_in(world->base.state, "hosts/" CLAUDE_LOADER "/sessions.json", text);
    show_pages(world, &started, BARE, "start s\nearlier/pear enter", "xterm", 0);
    expect_arguments(&started, RESUMED, "an earlier session");
    expect_contains(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(started.claude, "folder")), "pear-tree", "where it is started");
    forget(&started);
    cJSON_free(text);
    cJSON_Delete(record);
    spisor_memory_release(folder);
}

static void where_no_page_can_be_seen_claude_code_starts(host_world *world) {
    static const char *const BARE[] = {"open", NULL};
    static const char *const LOADER[] = {"open", "loader", NULL};
    static const char *const NOTHING[] = {NULL};
    started_loader started;
    show_pages(world, &started, BARE, "", "dumb", 0);
    expect_pages(world, "no page", "a terminal that is dumb");
    expect_arguments(&started, NOTHING, "a terminal that is dumb");
    forget(&started);
    write_in(world->signals, "pages.refuses", "");
    show_pages(world, &started, BARE, "", "xterm", 0);
    expect_arguments(&started, NOTHING, "a terminal that is refused");
    expect_contains(started.run.err, "the pages of cc cannot be shown, so Claude Code starts without them: the terminal is of no kind",
                    "why no page came");
    forget(&started);
    show_pages(world, &started, LOADER, "", "xterm", 1);
    CHECK(started.claude == NULL);
    expect_contains(started.run.err, "the terminal is of no kind that can be drawn on", "cc loader in such a terminal");
    forget(&started);
    forget_signal(world, "pages.refuses");
}

static void without_claude_code_it_says_how_to_get_it(host_world *world) {
    static const char *const BARE[] = {"open", NULL};
    char *claude = runtime_joined(world->bin, "claude" EXECUTABLE_ENDING);
    started_loader started;
    (void)runtime_remove_file_entry(claude);
    launch_with(world, &started, BARE, NULL, NULL, 1);
    CHECK(!exists_in(world->signals, "layers.log"));
    expect_refused(world, &started, "Claude Code was not found on your PATH", "install Claude Code", "without Claude Code");
    put_claude_on_the_path(world);
    spisor_memory_release(claude);
}

#if !defined(_WIN32)

/** Starts the loader in a job of its own, as a shell does; its process, also the job's. */
static pid_t start_job(host_world *world, const char *word) {
    char *path = loader_path(world);
    char **variables = variables_of(world);
    char *words[] = {path, (char *)word, NULL};
    forget_launch(world);
    pid_t job = fork();
    if (job == 0) {
        setpgid(0, 0);
        if (chdir(world->base.root) == 0) {
            execve(path, words, variables);
        }
        _exit(127);
    }
    setpgid(job, job);
    free_variables(variables);
    spisor_memory_release(path);
    return job;
}

/** Waits until job has stopped or ended and says so in *status; 0 when it did neither in time, which ends it. */
static int await_job(pid_t job, int *status) {
    double since = runtime_now_milliseconds();
    while (runtime_now_milliseconds() - since < WAIT_MILLISECONDS) {
        if (waitpid(job, status, WNOHANG | WUNTRACED) == job) {
            return 1;
        }
        runtime_pause_milliseconds(20);
    }
    kill(-job, SIGKILL);
    waitpid(job, status, 0);
    return 0;
}

/** Ctrl+Z stops the whole job, and Claude Code may stop itself alone; the shell has its prompt either way until `fg`. */
static void a_paused_claude_code_pauses_the_loader_and_goes_on_with_it(host_world *world) {
    for (int is_alone = 0; is_alone <= 1; is_alone++) {
        int status = 0;
        write_in(world->signals, "claude.running", "");
        pid_t job = start_job(world, "open");
        await_signal(world, "claude.running.reached");
        cJSON *claude = json_in(world->signals, "claude.json");
        const char *settings = cJSON_GetStringValue(cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(claude, "arguments"), 1));
        pid_t process = (pid_t)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(claude, "pid"));
        CHECK(kill(is_alone ? process : -job, SIGTSTP) == 0);
        CHECK(await_job(job, &status) && WIFSTOPPED(status));
        CHECK(is_there(settings));
        CHECK(kill(-job, SIGCONT) == 0);
        forget_signal(world, "claude.running");
        CHECK(await_job(job, &status) && WIFEXITED(status) && WEXITSTATUS(status) == 0);
        CHECK(!is_there(settings));
        cJSON_Delete(claude);
    }
}

/** What the loader says goes nowhere once its reader is gone, and Claude Code starts and answers all the same. */
static void a_reader_that_is_gone_stops_nothing(host_world *world) {
    int ends[2];
    int status = 0;
    int output = dup(1);
    int errors = dup(2);
    write_in(world->signals, "claude.exit", "7");
    CHECK(pipe(ends) == 0 && close(ends[0]) == 0);
    fflush(NULL);
    dup2(ends[1], 1);
    dup2(ends[1], 2);
    signal(SIGPIPE, SIG_DFL);
    pid_t job = start_job(world, "open");
    dup2(output, 1);
    dup2(errors, 2);
    close(output);
    close(errors);
    close(ends[1]);
    CHECK(await_job(job, &status) && WIFEXITED(status) && WEXITSTATUS(status) == 7);
    CHECK(exists_in(world->signals, "claude.json"));
    forget_signal(world, "claude.exit");
}

#endif

#if defined(_WIN32)
#define SHIM                                                                                                          \
    "@ECHO off\r\nGOTO start\r\n:find_dp0\r\nSET dp0=%~dp0\r\nEXIT /b\r\n:start\r\nSETLOCAL\r\nCALL :find_dp0\r\n"    \
    "\"%dp0%\\package\\claude.exe\"   %*\r\n"

/** No shell reads the argument, which would cut it at the line break and run what stands behind the &. */
static void an_argument_comes_whole_through_an_npm_shim(host_world *world) {
    static const char *const WORDS[] = {"open", "-p", "say \"hi\" & echo %PATH%\nand 100% \\\"", "", NULL};
    char *claude = runtime_joined(world->bin, "claude.exe");
    char *packaged = runtime_joined(world->bin, "package/claude.exe");
    started_loader started;
    (void)runtime_remove_file_entry(claude);
    write_file(packaged, "");
    copy_file(STAND_IN_CLAUDE_PATH, packaged);
    write_in(world->bin, "claude.cmd", SHIM);
    write_in(world->signals, "claude.exit", "7");
    launch_with(world, &started, WORDS, NULL, NULL, 7);
    expect_arguments(&started, WORDS + 1, "through npm's batch file");
    forget(&started);
    forget_signal(world, "claude.exit");
    spisor_memory_release(claude);
    spisor_memory_release(packaged);
}
#endif

static void the_stand_in_layers_open_for_claude_code(void) {
    host_world world;
    start_launch_world(&world, "launch w\xC3\xA4hrend 1", LAUNCHING_LOADER_PATH);
    it_starts_claude_code_with_what_was_typed(&world);
    it_goes_by_the_settings_of_the_user(&world);
    settings_written_meanwhile_lead_nowhere_else(&world);
    what_is_ours_alone_no_settings_replace(&world);
    inside_a_session_the_users_own_login_is_asked_for(&world);
    no_secret_of_the_user_is_in_the_note(&world);
    a_login_for_a_gateway_goes_nowhere_else(&world);
    an_address_is_not_used_without_the_login_for_it(&world);
    a_login_of_the_settings_goes_to_the_users_address_or_nowhere(&world);
    a_login_of_the_settings_may_have_its_address_beside_it(&world);
    the_token_of_the_front_door_goes_to_no_address_of_the_users(&world);
    an_address_set_inside_a_session_is_the_users(&world);
    what_sends_no_prompt_through_the_front_door_is_left_alone(&world);
    a_session_for_the_background_is_not_left_unsaid(&world);
    a_lost_map_is_told(&world);
    an_address_anywhere_stops_the_start(&world);
    without_the_front_doors_address_nothing_starts(&world);
    let_programs_be_interrupted();
    a_stop_while_the_layers_form_starts_nothing(&world);
    a_stop_while_the_front_door_is_asked_starts_nothing(&world);
    a_stop_right_before_the_start_starts_nothing(&world);
    a_stop_while_the_sizes_are_learned_ends_the_question(&world);
    the_lines_are_said_again_only_after_claude_code_ran(&world);
    a_stop_while_claude_code_runs_is_claude_codes(&world);
    a_stop_while_the_layers_leave_ends_their_time(&world);
    the_settings_of_a_killed_loader_go_once_its_claude_code_has_ended(&world);
    without_words_it_shows_its_pages(&world);
    an_earlier_session_goes_on_in_its_folder(&world);
    where_no_page_can_be_seen_claude_code_starts(&world);
    without_claude_code_it_says_how_to_get_it(&world);
    the_loaders_own_words_start_nothing(&world);
#if defined(_WIN32)
    an_argument_comes_whole_through_an_npm_shim(&world);
#else
    put_claude_on_the_path(&world);
    a_paused_claude_code_pauses_the_loader_and_goes_on_with_it(&world);
    a_reader_that_is_gone_stops_nothing(&world);
#endif
    finish_world(&world);
}

/** A machine with the loader as it is built, whose front door says ready once it runs. */
static void start_built_world(host_world *world, const char *label, const char *ready) {
    start_launch_world(world, label, LOADER_PATH);
    world->fixture_ready = ready;
    world->front_door_language = "fixture-one";
}

static void the_loader_as_it_is_built_opens_the_layers(void) {
    static const char *const BARE[] = {"open", NULL};
    host_world world;
    started_loader started;
    start_built_world(&world, "built", DOOR(", \"address\": \"" ADDRESS "\""));
    write_in(world.signals, "claude.running", "");
    begin(&world, &started, BARE, NULL, NULL);
    await_signal(&world, "claude.running.reached");
    double layer = process_of_front_door(&world);
    CHECK(runtime_process_is_alive(layer));
    forget_signal(&world, "claude.running");
    end(&world, &started, 0, "through the installed runtime");
    check_text(variable_of(&started, "ANTHROPIC_BASE_URL"), ADDRESS, "the front door");
    check_text(variable_of(&started, "ANTHROPIC_AUTH_TOKEN"), "placeholder", "what it signs in with");
    expect_contains(variable_of(&started, "SPISOR_LAUNCH"), "ANTHROPIC_AUTH_TOKEN", "what a launch inside goes by");
    CHECK(gone_within((long)layer, STOP_ALLOWANCE));
    forget(&started);
    finish_world(&world);
}

/** The process of a front door that is another one than ended, once it is ready; 0 when none comes. */
static long next_front_door(const host_world *world, long ended) {
    double since = runtime_now_milliseconds();
    while (runtime_now_milliseconds() - since < WAIT_MILLISECONDS) {
        double running = process_of_front_door(world);
        if (!isnan(running) && (long)running != ended && runtime_process_is_alive(running)) {
            return (long)running;
        }
        runtime_pause_milliseconds(50);
    }
    return 0;
}

static int is_said_within(const started_loader *started, const char *text, double milliseconds) {
    double since = runtime_now_milliseconds();
    int is_said = 0;
    while (!is_said && runtime_now_milliseconds() - since < milliseconds) {
        char *said = whole_file(started->run.err_path);
        is_said = said != NULL && strstr(said, text) != NULL;
        spisor_memory_release(said);
        runtime_pause_milliseconds(50);
    }
    return is_said;
}

/** The last front door may have ended before the loader saw it ready, though it was, which is told as the reason then. */
static void expect_reason_of_giving_up(const char *said) {
    int was_ready = said != NULL && strstr(said, "ended before it was ready") == NULL;
    expect_contains(said, was_ready ? "fix: close the application and start it again" : "fix: try the launch again", "what to do about it");
}

/** Claude Code goes on beside a front door that ends time and again, and its user is told once nobody starts it any more. */
static void a_front_door_given_up_is_said_beside_claude_code(void) {
    static const char *const BARE[] = {"open", NULL};
    host_world world;
    started_loader started;
    long door = 0;
    start_built_world(&world, "given up", DOOR(", \"address\": \"" ADDRESS "\""));
    write_in(world.signals, "claude.running", "");
    begin(&world, &started, BARE, NULL, NULL);
    await_signal(&world, "claude.running.reached");
    for (int ends = 0; ends < ENDS_UNTIL_GIVEN_UP; ends++) {
        door = next_front_door(&world, door);
        CHECK(door > 0);
        if (door > 0) {
            meet_process(door);
            kill_pid(door);
        }
    }
    CHECK(is_said_within(&started, "so this application lost its plugins", WAIT_MILLISECONDS));
    forget_signal(&world, "claude.running");
    end(&world, &started, 0, "beside a front door that was given up");
    expect_reason_of_giving_up(started.run.err);
    forget(&started);
    finish_world(&world);
}

static void a_front_door_that_refuses_is_said_with_its_reason(void) {
    static const char *const BARE[] = {"open", NULL};
    host_world world;
    started_loader started;
    start_built_world(&world, "refusing", "refuse");
    launch_with(&world, &started, BARE, NULL, NULL, 1);
    expect_refused(&world, &started, "the fixture session host refused", "the fixture fix", "a front door that refuses");
    finish_world(&world);
}

/** Puts the stand-in where the vendor's command finds its shell on Windows, and its two programs elsewhere. */
static char *lay_out_vendors_shell(const host_world *world) {
#if defined(_WIN32)
    char *system = runtime_joined(world->base.root, "vendor");
    char *shell = runtime_joined(system, "System32/WindowsPowerShell/v1.0/powershell.exe");
    write_file(shell, "");
    copy_file(STAND_IN_CLAUDE_PATH, shell);
    spisor_memory_release(shell);
    return system;
#else
    char *fetcher = runtime_joined(world->bin, "curl");
    char *shell = runtime_joined(world->bin, "bash");
    copy_file(STAND_IN_CLAUDE_PATH, fetcher);
    copy_file(STAND_IN_CLAUDE_PATH, shell);
    spisor_memory_release(fetcher);
    spisor_memory_release(shell);
    return spisor_memory_duplicate_text("of no use here");
#endif
}

static void expect_registered(const host_world *world, int is_registered, const char *label) {
    cJSON *registration = registration_in(world, CLAUDE_LOADER);
    char *settings = text_in(world->base.user, ".claude/settings.json");
    int is_entered = settings != NULL && strstr(settings, "spisor@spisor") != NULL;
    if ((registration != NULL) != is_registered || is_entered != is_registered ||
        exists_in(world->base.state, "entries/" CLAUDE_LOADER "/hooks/hooks.json") != is_registered) {
        fprintf(stderr, "%s: the loader is%s registered and%s entered in Claude Code\n", label, registration == NULL ? " not" : "",
                is_entered ? "" : " not");
        check_failures++;
    }
    spisor_memory_release(settings);
    cJSON_Delete(registration);
}

/** Expects what the page ran to have found the headers of the user alone, also inside a session, whose launch added one. */
static void expect_users_headers(const host_world *world) {
    cJSON *called = json_in(world->signals, "installer.json");
    const cJSON *found = cJSON_GetObjectItemCaseSensitive(called, "environment");
    const char *headers = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(found, "ANTHROPIC_CUSTOM_HEADERS"));
    check_text(headers == NULL ? "unset" : headers, "x-of-the-user: 1", "the headers of what a page runs");
    cJSON_Delete(called);
}

/** The loader was installed before Claude Code, which its page then has the vendor install. */
static void claude_code_installed_from_the_page_is_registered(void) {
    static const char *const BARE[] = {"open", NULL};
    host_world world;
    started_loader started;
    start_claude_world(&world, "from the page");
    char *claude = runtime_joined(world.bin, "claude" EXECUTABLE_ENDING);
    char *system = lay_out_vendors_shell(&world);
    CHECK(remove(claude) == 0);
    list_loader_program_at(&world.base, LAUNCHING_LOADER_PATH);
    write_catalog(&world.base);
    expect_install(&world, NULL, 0, "Claude Code was not found on your PATH", "before Claude Code");
    cJSON *target = cJSON_CreateString(claude);
    char *text = cJSON_PrintUnformatted(target);
    write_in(world.signals, "claude.installs", text);
    world.terminal_attached = 1;
    write_in(world.signals, "pages.keys", "application enter\nno enter\n");
    launch_with(&world, &started, BARE, "SystemRoot", system, 0);
    CHECK(!is_there(claude) && !exists_in(world.signals, "installer.json"));
    expect_registered(&world, 0, "after a no");
    forget(&started);
    write_in(world.signals, "pages.keys", "application enter\nyes enter\n");
    cJSON *inside = world_environment(&world);
    set_variable(inside, "SystemRoot", system);
    set_variable(inside, "ANTHROPIC_CUSTOM_HEADERS", "x-of-the-user: 1\nx-claude-code-proxy-upstream: https://api.example");
    begin_in(&world, &started, BARE, inside);
    end(&world, &started, 0, "after a yes");
    cJSON_Delete(inside);
    CHECK(is_there(claude) && exists_in(world.signals, "installer.json"));
    expect_users_headers(&world);
    expect_registered(&world, 1, "after a yes");
    forget(&started);
    cJSON_free(text);
    cJSON_Delete(target);
    spisor_memory_release(system);
    spisor_memory_release(claude);
    finish_world(&world);
}

/** An install that was cut short leaves the entry in Claude Code to the next start, which makes it before anything else. */
static void a_start_finishes_what_an_install_left(void) {
    static const char *const BARE[] = {"open", NULL};
    host_world world;
    started_loader started;
    start_claude_world(&world, "finishing");
    put_claude_on_the_path(&world);
    list_acting_front_door(&world.base);
    list_loader_program_at(&world.base, LOADER_STOPPED_PATH);
    write_catalog(&world.base);
    world.stops_at = "read";
    expect_install(&world, NULL, 1, NULL, "cut short");
    world.stops_at = NULL;
    CHECK(!exists_in(world.base.state, "entries/" CLAUDE_LOADER "/hooks/hooks.json"));
    world.fixture_ready = "refuse";
    world.front_door_language = "fixture-one";
    launch_with(&world, &started, BARE, NULL, NULL, 1);
    expect_refused(&world, &started, "the fixture session host refused", "the fixture fix", "after it");
    CHECK(exists_in(world.base.state, "entries/" CLAUDE_LOADER "/hooks/hooks.json"));
    finish_world(&world);
}

int main(void) {
    user_path_guard guard;
    guard_user_path(&guard);
    the_stand_in_layers_open_for_claude_code();
    claude_code_installed_from_the_page_is_registered();
    the_loader_as_it_is_built_opens_the_layers();
    a_front_door_that_refuses_is_said_with_its_reason();
    a_front_door_given_up_is_said_beside_claude_code();
    a_start_finishes_what_an_install_left();
    expect_user_path_unchanged(&guard);
    return check_summary("launch_test");
}
