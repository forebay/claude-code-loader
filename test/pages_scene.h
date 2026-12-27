#ifndef PAGES_SCENE_H
#define PAGES_SCENE_H

/**
 * @file
 * `cc`'s pages over the real `forebay.flow`, `config`, `places` and `pages.0`, in a home and a checkout of the test's own.
 * What needs a machine with plugins on it is a stand-in: `ui` names the front door alone, and the pages of the providers
 * offer what the test says and pick the model the test names. A test defines MODEL_SCENE_FOLDER first (model_scene.h).
 */

#include "model_scene.h"

#if !defined(_WIN32)
#include <unistd.h>
#endif

#include "cli/refusal.h"
#include "library_symbol.h"
#include "now.h"
#include "pages/claude_pages.h"
#include "spisor/allocation.h"
#include "system.h"

#define WHOLE_SCENE SCRATCH_PATH "/" MODEL_SCENE_FOLDER
#define USER_FOLDER WHOLE_SCENE "/user"
#define ORCHARD USER_FOLDER "/orchard"
#define RECORD WHOLE_SCENE "/record"
#define CLAUDE_ANSWERS WHOLE_SCENE "/claude"
#define MOST_OFFERED 4
#define LIMITS_RECORD SETTINGS_FOLDER "/limits.json"
#define WEEK_HEADER "anthropic-ratelimit-unified-7d-"
#define FIVE_HOURS_HEADER "anthropic-ratelimit-unified-5h-"
#define MODELS_HEADER "anthropic-ratelimit-unified-usage-scopes"
#define MOST_PLUGINS 8

/** One provider as the stand-in offers it; without a model it has not said what it offers. */
typedef struct offered_provider {
    const char *name;
    forebay_pages_model models[2];
} offered_provider;

typedef struct pages_scene {
    scene models;
    cJSON *environment;
    cJSON *start_refusal;
    claude_session session;
    claude_pages_place place;
    claude_pages *pages;
    /** The words Claude Code was to be started with, NULL while it was not. */
    cJSON *started;
    /** The folder it was to be started in, empty for the user's. */
    char started_in[512];
} pages_scene;

/** What the stand-ins answer, set by a test before it opens the pages. */
static struct {
    int is_read;
    offered_provider providers[MOST_OFFERED];
    size_t provider_count;
    size_t plugin_count;
    /** Why `ui` answers nothing, NULL when it does. */
    const char *plugins_refusal;
    /** What a pick answers. */
    const char *picked_provider;
    const char *picked_model;
    const char *picked_name;
    const forebay_pages_chooser *chooser;
    const terminal_writer *writer;
    const runtime_config_plugin *front_door;
    /** Claude Code's path, NULL while it is not there. */
    const char *claude;
    /** Why it cannot be looked for, NULL when it can. */
    const char *search_refusal;
    /** How often the loader was registered in it, and why it cannot be, NULL when it can. */
    int registered_count;
    const char *unregistered;
} stand_in;

/* The ui. */

static inline spisor_status scene_session(void *context, const runtime_ui_session_argument *argument, runtime_ui_session_answer *answer,
                                          spisor_refusal *refusal) {
    static runtime_ui_session_plugin plugins[MOST_PLUGINS];
    (void)context;
    check_text(argument->loader, "claude-code-loader", "whose plugins are asked for");
    if (stand_in.plugins_refusal != NULL) {
        refusal->detail = spisor_memory_duplicate_text(stand_in.plugins_refusal);
        refusal->fix = spisor_memory_duplicate_text("mend the file");
        return SPISOR_REFUSED;
    }
    for (size_t index = 0; index < MOST_PLUGINS; index++) {
        plugins[index].id = "another-plugin";
        plugins[index].config = NULL;
    }
    plugins[0].id = "claude-code-proxy";
    plugins[0].config = stand_in.front_door;
    answer->plugins = plugins;
    answer->plugin_count = stand_in.plugin_count;
    return SPISOR_OK;
}

static inline void scene_release_session(void *context, runtime_ui_session_answer *answer) {
    (void)context;
    answer->plugins = NULL;
}

/* The pages of the providers. */

static inline spisor_status scene_tell(void *context, const char *page) {
    terminal_row row = SPISOR_INIT(terminal_row);
    static const terminal_key KEYS[] = {{"enter", "choose"}};
    (void)context;
    row.id = "picked";
    row.label = "the model of the test";
    row.keys = KEYS;
    row.key_count = 1;
    stand_in.writer->title(stand_in.writer->context, page, "");
    return stand_in.writer->row(stand_in.writer->context, &row);
}

static inline spisor_status scene_chosen(void *context, const char *page, const char *row, const char *key) {
    forebay_pages_choice choice = SPISOR_INIT(forebay_pages_choice);
    (void)context, (void)row, (void)key;
    if (strncmp(page, PROVIDER_PAGES "pick/", strlen(PROVIDER_PAGES "pick/")) != 0) {
        return SPISOR_OK;
    }
    choice.question = page + strlen(PROVIDER_PAGES "pick/");
    choice.id = "one:whatever";
    choice.name = stand_in.picked_name;
    choice.provider = stand_in.picked_provider;
    choice.model = stand_in.picked_model;
    CHECK(stand_in.chooser->chosen(stand_in.chooser->context, &choice) == SPISOR_OK);
    return stand_in.writer->back(stand_in.writer->context);
}

static inline spisor_status scene_left(void *context, const char *page) {
    (void)context, (void)page;
    return SPISOR_OK;
}

static inline spisor_status scene_open(void *context, const forebay_pages_open_argument *argument, forebay_pages_handle **pages,
                                       const terminal_program **program, spisor_refusal *refusal) {
    static const terminal_program PROGRAM = {sizeof(terminal_program), NULL, scene_tell, scene_chosen, NULL, scene_left, NULL};
    (void)context, (void)refusal;
    check_text(argument->prefix, PROVIDER_PAGES, "what the pages of the providers begin with");
    check_text(argument->plugin_pages, PLUGIN_PAGES, "where they find those of the plugins");
    stand_in.writer = argument->writer;
    stand_in.chooser = argument->chooser;
    *pages = (forebay_pages_handle *)&stand_in;
    *program = &PROGRAM;
    return SPISOR_OK;
}

static inline void scene_close(void *context, forebay_pages_handle *pages) {
    (void)context, (void)pages;
}

static inline spisor_status scene_offers(void *context, forebay_pages_handle *pages, forebay_pages_offers_answer *answer,
                                         spisor_refusal *refusal) {
    static forebay_pages_provider providers[MOST_OFFERED];
    (void)context, (void)refusal;
    CHECK(pages == (forebay_pages_handle *)&stand_in);
    for (size_t index = 0; index < stand_in.provider_count; index++) {
        const offered_provider *offered = &stand_in.providers[index];
        size_t count = offered->models[0].id == NULL ? 0 : offered->models[1].id == NULL ? 1 : 2;
        providers[index] = (forebay_pages_provider){offered->name, count > 0, offered->models, count};
    }
    answer->is_read = (uint32_t)stand_in.is_read;
    answer->providers = providers;
    answer->provider_count = stand_in.is_read ? stand_in.provider_count : 0;
    return SPISOR_OK;
}

static inline void scene_release_offers(void *context, forebay_pages_offers_answer *answer) {
    (void)context, (void)answer;
}

static inline void scene_release_refusal(void *context, spisor_refusal *refusal) {
    (void)context, (void)refusal;
}

/* The scene. */

static inline void write_scene_file(const char *folder, const char *name, const char *text) {
    char path[2048];
    snprintf(path, sizeof path, "%s/%s", folder, name);
    CHECK(spisor_make_directories(folder) == SPISOR_OK);
    CHECK(spisor_replace_file(path, (const uint8_t *)text, strlen(text)) == SPISOR_OK);
}

static inline void remove_scene_file(const char *folder, const char *name) {
    char path[2048];
    snprintf(path, sizeof path, "%s/%s", folder, name);
    (void)remove(path);
}

/** The text of a file, freed; NULL when it is not there. */
static inline char *read_scene_file(const char *folder, const char *name) {
    char path[2048];
    size_t length = 0;
    spisor_read_outcome outcome;
    snprintf(path, sizeof path, "%s/%s", folder, name);
    return (char *)spisor_read_file_reporting(path, &length, &outcome);
}

/** Puts the stand-in for Claude Code into folder under another name. */
static inline void place_program(const char *folder, const char *name) {
    char path[2048];
    snprintf(path, sizeof path, "%s/%s", folder, name);
    CHECK(spisor_make_directories(folder) == SPISOR_OK);
#if defined(_WIN32)
    CHECK(CopyFileA(FAKE_CLAUDE_PATH, path, FALSE));
#else
    (void)remove(path);
    CHECK(symlink(FAKE_CLAUDE_PATH, path) == 0);
#endif
}

/** Two providers: Plum with Stone One and Stone Two, and Quince with Pome. */
static inline void offer_everything(void) {
    memset(&stand_in, 0, sizeof stand_in);
    stand_in.is_read = 1;
    stand_in.providers[0] = (offered_provider){"Plum", {{"plum:one", "Stone One", "one"}, {"plum:two", "Stone Two", "two"}}};
    stand_in.providers[1] = (offered_provider){"Quince", {{"quince:pome", "Pome", "pome"}}};
    stand_in.provider_count = 2;
    stand_in.plugin_count = 3;
    stand_in.claude = FAKE_CLAUDE_PATH;
}

/* What the stand-in for Claude Code answers (fake_claude.c). */

static inline void answer_claude(const char *name, const char *text) {
    write_scene_file(CLAUDE_ANSWERS, name, text);
}

#define SIGNED_IN "{\"loggedIn\": true, \"authMethod\": \"claude.ai\", \"loginExpiresAt\": \"2027-01-14T10:00:00.000Z\"}"
#define SIGNED_OUT "{\"loggedIn\": false, \"authMethod\": \"none\", \"loginExpiresAt\": null}"

/** The rules of auto mode, one of them the user's own, without a title. */
#define SOME_RULES                                                                                                     \
    "{\"allow\": [\"Transient Retry: Running what failed once more\", \"Security Discussion: Reading and explaining\"], "    \
    "\"soft_deny\": [\"Git Destructive: A force-push, or a branch taken away\", \"Never prune in March\"], "              \
    "\"hard_deny\": [\"Exfil Scouting: Looking for a way out for what is secret\"], \"environment\": [\"Our farm\"]}\n"

/** A Claude Code of today that is signed in, and was asked nothing yet. */
static inline void answer_as_claude(void) {
    static const char *const ENDINGS[] = {".hang", ".go", ".code", ".err"};
    static const char *const NAMES[] = {"version", "auth-status", "auth-login", "update", "agents", "attach-7c5", "plugin-list", "plugin-enable", "plugin-disable",
                                        "plugin-update", "plugin-install", "plugin-uninstall", "plugin-marketplace-add", "mcp-list", "mcp-login",
                                        "auto-mode-config"};
    for (size_t name = 0; name < sizeof NAMES / sizeof *NAMES; name++) {
        for (size_t ending = 0; ending < sizeof ENDINGS / sizeof *ENDINGS; ending++) {
            char file[64];
            snprintf(file, sizeof file, "%s%s", NAMES[name], ENDINGS[ending]);
            remove_scene_file(CLAUDE_ANSWERS, file);
        }
    }
    remove_scene_file(CLAUDE_ANSWERS, "calls");
    answer_claude("version.out", "2.1.358 (Claude Code)\n");
    answer_claude("auth-status.out", SIGNED_IN);
    answer_claude("agents.out", "[]\n");
    answer_claude("plugin-list.out", "{\"installed\": [], \"available\": []}\n");
    answer_claude("auto-mode-config.out", SOME_RULES);
}

/* The sessions Claude Code and the record of the loader know. */

#define MEADOW USER_FOLDER "/meadow"
#define AGENT(kind, id, name, folder, rest)                                                                            \
    "{\"kind\": \"" kind "\", \"sessionId\": \"" id "\", \"name\": \"" name "\", \"cwd\": \"" folder "\", " rest "}"
#define THREE_OPEN                                                                                                     \
    "[" AGENT("interactive", "fence", "Paint the fence", MEADOW, "\"status\": \"waiting\", \"waitingFor\": \"permission prompt\"") \
    ", " AGENT("interactive", "gate", "Fix the gate", ORCHARD, "\"status\": \"busy\"")                               \
    ", " AGENT("background", "apples", "Count the apples", ORCHARD, "\"id\": \"7c5\", \"state\": \"done\"") "]"
#define SEEN(id, folder, title) "{\"id\": \"" id "\", \"folder\": \"" folder "\", \"seenAt\": 1000, \"model\": \"opus\", \"title\": " title "}"
#define RECORDED                                                                                                       \
    "[" SEEN("gate", ORCHARD, "\"Fix the gate\"") ", " SEEN("quince", ORCHARD, "\"Plant the quince\"") ", "            \
    SEEN("4f1c9a77", MEADOW, "null") "]"

/* The servers of Claude Code. Every key in them has the word secret in it. */

#define SERVERS_OF_USER                                                                                                \
    "{\"mcpServers\": {\"weather\": {\"type\": \"http\", \"url\": \"https://mcp.weather.example/secret-path\", "           \
    "\"headers\": {\"Authorization\": \"Bearer secret-header\"}}, "                                                    \
    "\"barn\": {\"command\": \"npx\", \"args\": [\"barn\", \"--key=secret-argument\"], \"env\": {\"KEY\": \"secret-variable\"}}}}"
#define SERVERS_OF_PROJECT "{\"mcpServers\": {\"seeds\": {\"type\": \"http\", \"url\": \"https://mcp.seeds.example/mcp\"}}}"
#define CHECKED_SERVERS                                                                                                \
    "Checking MCP server health\n\n"                                                                                   \
    "weather: https://mcp.weather.example/secret-path (HTTP) - ! Needs authentication\n"                               \
    "barn: npx barn --key=secret-argument - x Failed to connect: CONNECTION_CLOSED\n"                                  \
    "seeds: https://mcp.seeds.example/mcp (HTTP) - o Pending approval\n"                                               \
    "plugin:harvest:db: node secret-argument - v Connected\n"                                                          \
    "claude.ai Calendar: https://calendar.example/mcp - ! Needs authentication\n\n"

static inline void add_servers(void) {
    write_scene_file(USER_FOLDER, ".claude.json", SERVERS_OF_USER);
    write_scene_file(ORCHARD, ".mcp.json", SERVERS_OF_PROJECT);
}

/* The plugins Claude Code tells of. */

#define SOME_PLUGINS                                                                                                   \
    "{\"installed\": ["                                                                                                \
    "{\"id\": \"pruning@orchard-tools\", \"version\": \"1.4.0\", \"scope\": \"user\", \"enabled\": true},"              \
    "{\"id\": \"grafting@orchard-tools\", \"version\": \"0.9.2\", \"scope\": \"user\", \"enabled\": true, "             \
    "\"description\": \"Grafts one plan onto another\", "                                                             \
    "\"errors\": [\"Its hook names a program that is not there: graft-check\"]},"                                      \
    "{\"id\": \"weather@meadow\", \"version\": \"2.0.1\", \"scope\": \"user\", \"enabled\": false},"                    \
    "{\"id\": \"weather@meadow\", \"version\": \"2.0.1\", \"scope\": \"project\", \"enabled\": true},"                  \
    "{\"id\": \"review@builtin\", \"scope\": \"user\", \"enabled\": true}],"                                        \
    "\"available\": ["                                                                                                 \
    "{\"pluginId\": \"beekeeping@orchard-tools\", \"description\": \"Keeps the hives in order\"},"                    \
    "{\"pluginId\": \"cider@orchard-tools\", \"description\": \"Presses what is ripe\"},"                             \
    "{\"pluginId\": \"compost@meadow\", \"description\": \"Turns the heap once a week\"}]}\n"

#define ONE "{\"provider\": \"Plum\", \"model\": \"one\", \"name\": \"Stone One\"}"
#define TWO "{\"provider\": \"Plum\", \"model\": \"two\", \"name\": \"Stone Two\"}"
#define GRAIN "{\"provider\": \"Quince\", \"model\": \"grain\", \"name\": \"Grain\"}"

static inline void set_scene_variable(pages_scene *scene, const char *name, const char *value) {
    cJSON_DeleteItemFromObject(scene->environment, name);
    CHECK(cJSON_AddStringToObject(scene->environment, name, value) != NULL);
}

static inline void scene_start(void *context, const cJSON *words, const char *folder) {
    pages_scene *scene = context;
    cJSON_Delete(scene->started);
    scene->started = cJSON_Duplicate(words, 1);
    snprintf(scene->started_in, sizeof scene->started_in, "%s", folder == NULL ? "" : folder);
}

static inline int scene_find(void *context, char **binary, cJSON **refusal) {
    (void)context;
    int is_refused = stand_in.search_refusal != NULL;
    *refusal = is_refused ? cli_refusal(&stand_in.search_refusal, 1, "make it readable") : NULL;
    *binary = is_refused || stand_in.claude == NULL ? NULL : spisor_memory_duplicate_text(stand_in.claude);
    return !is_refused && (stand_in.claude == NULL || *binary != NULL);
}

static inline int scene_register(void *context, cJSON **refusal) {
    (void)context;
    CHECK(stand_in.claude != NULL);
    stand_in.registered_count++;
    *refusal = stand_in.unregistered == NULL ? NULL : cli_refusal(&stand_in.unregistered, 1, "free some of it");
    return *refusal == NULL;
}

/** Lays out the scene, whose pages are opened by open_pages, with stored in the settings of the front door. */
static inline void lay_out_scene(pages_scene *scene, const char *stored) {
    memset(scene, 0, sizeof *scene);
    open_scene(&scene->models, stored, "[]", 0);
    stand_in.front_door = &scene->models.plugin;
    scene->environment = cJSON_CreateObject();
    set_scene_variable(scene, "HOME", USER_FOLDER);
    set_scene_variable(scene, "USERPROFILE", USER_FOLDER);
    answer_as_claude();
    set_scene_variable(scene, "FAKE_CLAUDE_FOLDER", CLAUDE_ANSWERS);
    set_scene_variable(scene, "SPISOR_HOME", PORTABLE);
    set_scene_variable(scene, "SPISOR_STATE", WHOLE_SCENE "/state");
    set_scene_variable(scene, "SPISOR_CACHE", WHOLE_SCENE "/cache");
    set_scene_variable(scene, "SPISOR_SECRETS", WHOLE_SCENE "/secrets");
    CHECK(spisor_make_directories(USER_FOLDER "/.claude") == SPISOR_OK);
    write_scene_file(ORCHARD "/.git", "HEAD", "ref: refs/heads/main\n");
    remove_scene_file(USER_FOLDER "/.claude", "settings.json");
    remove_scene_file(RECORD, "sessions.json");
    remove_scene_file(USER_FOLDER, ".claude.json");
    remove_scene_file(USER_FOLDER "/.claude", ".credentials.json");
    remove_scene_file(ORCHARD, ".mcp.json");
    remove_scene_file(SETTINGS_FOLDER, "limits.json");
    scene->session = (claude_session){.environment = scene->environment, .folder = ORCHARD, .loader_id = "claude-code-loader"};
}

/** Has the front door keep headers, at most eight, of an answer that came at now, in milliseconds; one without a value did not come. */
static inline void keep_limits(const forebay_pair *headers, size_t count, double now) {
    const forebay_routing_definition *flow = forebay_routing_definition_of();
    forebay_keep_headers_argument argument = SPISOR_INIT(forebay_keep_headers_argument);
    forebay_keep_headers_answer answer = SPISOR_INIT(forebay_keep_headers_answer);
    const char *names[8];
    forebay_pair came[8];
    size_t came_count = 0;
    for (size_t index = 0; index < count; index++) {
        names[index] = headers[index].name;
        if (headers[index].value != NULL) {
            came[came_count++] = headers[index];
        }
    }
    argument.record_file = LIMITS_RECORD;
    argument.names = names;
    argument.name_count = count;
    argument.headers = came;
    argument.header_count = came_count;
    argument.status = 200;
    argument.now = now;
    argument.door = "the door of the test";
    argument.login = 1;
    CHECK(spisor_make_directories(SETTINGS_FOLDER) == SPISOR_OK);
    CHECK(flow->keep_headers(flow->context, &argument, &answer, NULL) == SPISOR_OK);
    check_text(answer.unkept == NULL ? "kept" : answer.unkept, "kept", "the limits of an answer");
    flow->release_keep_headers_answer(flow->context, &answer);
}

static inline void sign_in(pages_scene *scene) {
    set_scene_variable(scene, "CLAUDE_CODE_OAUTH_TOKEN", "an-invented-token");
}

/** Has the record tell of a session of the orchard, seen minutes ago. */
static inline void record_session(int minutes) {
    char text[512];
    snprintf(text, sizeof text, "[{\"id\": \"a\", \"folder\": \"%s\", \"seenAt\": %.0f, \"model\": null, \"title\": \"Fix the gate\"}]",
             ORCHARD, (double)now_milliseconds() - minutes * 60000.0);
    write_scene_file(RECORD, "sessions.json", text);
}

/** Makes the pages of what was laid out; claude_pages_open is the caller's. */
static inline void make_pages(pages_scene *scene) {
    static runtime_ui_definition ui;
    static forebay_pages_definition providers;
    ui.size = (uint32_t)sizeof ui;
    ui.session = scene_session;
    ui.release_session_answer = scene_release_session;
    providers = (forebay_pages_definition){(uint32_t)sizeof providers, NULL, scene_open, scene_close, scene_release_refusal,
                                           scene_offers, scene_release_offers};
    scene->place = (claude_pages_place){.session = &scene->session,
                                        .start_refusal = scene->start_refusal,
                                        .record = RECORD,
                                        .session_files = WHOLE_SCENE "/session-files",
                                        .flow = forebay_routing_definition_of(),
                                        .config = runtime_config_definition_of(),
                                        .ui = &ui,
                                        .processes = table_of_library(RUNTIME_PATH, "runtime_processes_definition_of"),
                                        .places = runtime_places_definition_of(),
                                        .paths = runtime_paths_definition_of(),
                                        .plugin_pages = table_of_library(RUNTIME_PATH, "runtime_pages_definition_of"),
                                        .provider_pages = &providers,
                                        .context = scene,
                                        .find = scene_find,
                                        .registers = scene_register,
                                        .start = scene_start};
    scene->pages = claude_pages_make(&scene->place);
    CHECK(scene->pages != NULL);
}

static inline void clear_scene(pages_scene *scene) {
    claude_pages_close(scene->pages, 0);
    cJSON_Delete(scene->started);
    cJSON_Delete(scene->start_refusal);
    cJSON_Delete(scene->environment);
    close_scene(&scene->models, NULL);
}

#endif
