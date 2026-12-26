#include "servers.h"

#include <string.h>

#include "checkout.h"
#include "claude.h"
#include "cli/refusal.h"
#include "find_claude.h"
#include "own_login.h"
#include "program/environment.h"
#include "said.h"
#include "server_address.h"
#include "spisor/allocation.h"
#include "spisor/json_file.h"
#include "spisor/path.h"
#include "system.h"
#include "text.h"

#define PROJECT_SERVERS_FILE ".mcp.json"
#define PROJECT_SETTINGS_FILE ".claude/settings.json"
#define LOCAL_SETTINGS_FILE ".claude/settings.local.json"

/** What is read of the files, and what is made of it; is_whole is 0 once memory ran out. */
typedef struct server_reading {
    cJSON *state;
    const cJSON *project;
    cJSON *settings;
    cJSON *servers;
    cJSON *unreadable;
    int is_whole;
} server_reading;

/** What path holds, NULL for none and for one that is noted as unreadable; path is freed. */
static cJSON *read_file(server_reading *reading, char *path) {
    spisor_json_file_state state = SPISOR_JSON_FILE_OUT_OF_MEMORY;
    cJSON *held = path == NULL ? NULL : spisor_read_json_file(path, &state);
    if (state == SPISOR_JSON_FILE_OUT_OF_MEMORY ||
        (state == SPISOR_JSON_FILE_UNREADABLE && !add_text_to(reading->unreadable, path))) {
        reading->is_whole = 0;
    }
    spisor_memory_release(path);
    return held;
}

static char *path_of(const char *folder, const char *name) {
    const char *segments[2] = {folder, name};
    return spisor_path_join(IS_WINDOWS, segments, 2);
}

static char folded(char character) {
    if (IS_WINDOWS && character == '\\') {
        return '/';
    }
    return IS_WINDOWS && character >= 'A' && character <= 'Z' ? (char)(character - 'A' + 'a') : character;
}

static int is_same_path(const char *left, const char *right) {
    while (*left != '\0' && folded(*left) == folded(*right)) {
        left++;
        right++;
    }
    return *left == '\0' && *right == '\0';
}

/** What state holds of the project whose folder is root, NULL for nothing. */
static const cJSON *project_of(const server_reading *reading, const char *root) {
    const cJSON *project;
    cJSON_ArrayForEach(project, member(reading->state, "projects")) {
        if (is_same_path(project->string, root)) {
            return project;
        }
    }
    return NULL;
}

static int names_server(const cJSON *settings, const char *list, const char *name) {
    const cJSON *names = member(settings, list);
    return cJSON_IsArray(names) && holds_text(names, name);
}

static int is_listed(const server_reading *reading, const char *list, const char *name) {
    const cJSON *settings;
    cJSON_ArrayForEach(settings, reading->settings) {
        if (names_server(settings, list, name)) {
            return 1;
        }
    }
    return names_server(reading->project, list, name);
}

static int are_all_approved(const server_reading *reading) {
    const cJSON *settings;
    cJSON_ArrayForEach(settings, reading->settings) {
        if (cJSON_IsTrue(member(settings, "enableAllProjectMcpServers"))) {
            return 1;
        }
    }
    return 0;
}

/** @implNote A server of the project comes with the repository, so Claude Code starts it only once the user approved it. */
static const char *state_of(const server_reading *reading, const char *scope, const char *name) {
    if (is_listed(reading, "disabledMcpServers", name)) {
        return "disabled";
    }
    if (strcmp(scope, "project") != 0) {
        return "on";
    }
    if (is_listed(reading, "disabledMcpjsonServers", name)) {
        return "rejected";
    }
    return are_all_approved(reading) || is_listed(reading, "enabledMcpjsonServers", name) ? "on" : "waits-for-approval";
}

static const char *kind_of(const cJSON *server) {
    const char *type = json_text(server, "type");
    return type != NULL ? type : json_text(server, "url") != NULL ? "http" : "stdio";
}

static cJSON *sign_in_words(const char *name, const cJSON *server) {
    const char *words[3] = {"mcp", "login", name};
    return json_text(server, "url") == NULL ? cJSON_CreateNull() : cJSON_CreateStringArray(words, 3);
}

static cJSON *read_server(const server_reading *reading, const char *scope, const cJSON *server) {
    cJSON *read = cJSON_CreateObject();
    char *address = server_address(server);
    int is_whole = read != NULL && address != NULL && cJSON_AddStringToObject(read, "name", server->string) != NULL &&
                   cJSON_AddStringToObject(read, "scope", scope) != NULL &&
                   cJSON_AddStringToObject(read, "kind", kind_of(server)) != NULL &&
                   cJSON_AddStringToObject(read, "address", address) != NULL &&
                   cJSON_AddStringToObject(read, "state", state_of(reading, scope, server->string)) != NULL &&
                   add_new_item(read, "signIn", sign_in_words(server->string, server));
    spisor_memory_release(address);
    return whole_or_nothing(read, is_whole);
}

static int is_among(const cJSON *servers, const char *name) {
    const cJSON *server;
    cJSON_ArrayForEach(server, servers) {
        if (strcmp(json_text(server, "name"), name) == 0) {
            return 1;
        }
    }
    return 0;
}

/** Adds each server holder has whose name no scope before it had. */
static void add_servers(server_reading *reading, const char *scope, const cJSON *holder) {
    const cJSON *server;
    cJSON_ArrayForEach(server, member(holder, "mcpServers")) {
        if (reading->is_whole && cJSON_IsObject(server) && !is_among(reading->servers, server->string)) {
            reading->is_whole = add_list_item(reading->servers, read_server(reading, scope, server));
        }
    }
}

/** Adds the servers of the project's file in folder and in each folder above it, the nearest first. */
static void add_project_servers(server_reading *reading, const char *folder) {
    char *at = path_of(folder, ".");
    while (at != NULL) {
        cJSON *file = read_file(reading, path_of(at, PROJECT_SERVERS_FILE));
        add_servers(reading, "project", file);
        cJSON_Delete(file);
        char *above = path_of(at, "..");
        int is_top = above != NULL && strcmp(above, at) == 0;
        reading->is_whole = reading->is_whole && above != NULL;
        spisor_memory_release(at);
        if (is_top) {
            spisor_memory_release(above);
            return;
        }
        at = above;
    }
    reading->is_whole = 0;
}

static void read_settings_file(server_reading *reading, const char *folder, const char *name) {
    cJSON *settings = read_file(reading, path_of(folder, name));
    if (settings != NULL && !add_list_item(reading->settings, settings)) {
        reading->is_whole = 0;
    }
}

/** @implNote What the user approves in a folder below the root of the checkout is kept at that root. */
static void read_settings(server_reading *reading, const char *home, const char *folder, const char *root) {
    read_settings_file(reading, home, CLAUDE_SETTINGS_FILE);
    read_settings_file(reading, folder, PROJECT_SETTINGS_FILE);
    read_settings_file(reading, folder, LOCAL_SETTINGS_FILE);
    if (!is_same_path(folder, root)) {
        read_settings_file(reading, root, LOCAL_SETTINGS_FILE);
    }
}

static void read_all(server_reading *reading, const claude_place *place, const char *home) {
    char *root = claude_project_folder(place->directory);
    if (root == NULL) {
        reading->is_whole = 0;
        return;
    }
    if (spisor_program_variable(place->environment, CLAUDE_HOME_VARIABLE) != NULL ||
        spisor_program_user_home(place->environment) != NULL) {
        reading->state = read_file(reading, claude_state_file(place->environment));
    }
    reading->project = project_of(reading, root);
    read_settings(reading, home, place->directory, root);
    add_servers(reading, "local", reading->project);
    add_project_servers(reading, place->directory);
    add_servers(reading, "user", reading->state);
    spisor_memory_release(root);
}

cJSON *claude_servers(const claude_place *place, cJSON **refusal) {
    char *home = spisor_program_home(place->environment, CLAUDE_HOME_PLACES, CLAUDE_HOME_PLACE_COUNT, refusal);
    if (home == NULL) {
        return NULL;
    }
    server_reading reading = {NULL, NULL, cJSON_CreateArray(), cJSON_CreateArray(), cJSON_CreateArray(), 1};
    reading.is_whole = reading.settings != NULL && reading.servers != NULL && reading.unreadable != NULL;
    if (reading.is_whole) {
        read_all(&reading, place, home);
    }
    cJSON *answer = cJSON_CreateObject();
    int is_whole = add_new_item(answer, "servers", reading.servers) & add_new_item(answer, "unreadable", reading.unreadable);
    cJSON_Delete(reading.settings);
    cJSON_Delete(reading.state);
    spisor_memory_release(home);
    return whole_or_nothing(answer, is_whole && reading.is_whole);
}
