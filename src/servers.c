#include "servers.h"

#include <string.h>

#include "checkout.h"
#include "claude.h"
#include "environment/settings_files.h"
#include "find_claude.h"
#include "own_login.h"
#include "path_in.h"
#include "program/environment.h"
#include "real_folder.h"
#include "said.h"
#include "server_address.h"
#include "settings_file.h"
#include "spisor/allocation.h"
#include "spisor/json_file.h"
#include "spisor/path.h"
#include "system.h"
#include "text.h"

#define PROJECT_SERVERS_FILE ".mcp.json"
#define APPROVED_SERVERS "enabledMcpjsonServers"
#define REJECTED_SERVERS "disabledMcpjsonServers"

/**
 * What is read of the files, and what is made of it; is_whole is 0 once memory ran out. `users` are the user's settings for
 * every project, `shared` those the project's repository brings, and `own` the user's for the project alone.
 * `is_project_trusted` is whether the folder the project is filed under is trusted, `is_trusted` whether that or one between
 * it and the folder Claude Code is started in is.
 */
typedef struct server_reading {
    cJSON *state;
    const cJSON *project;
    int is_project_trusted;
    int is_trusted;
    cJSON *users;
    cJSON *shared;
    cJSON *own;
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

static char with_slash(char character) {
    return IS_WINDOWS && character == '\\' ? '/' : character;
}

/** @implNote Claude Code writes a `/` on Windows too, and keeps two spellings of one folder apart by their letters. */
static int is_same_path(const char *left, const char *right) {
    while (*left != '\0' && with_slash(*left) == with_slash(*right)) {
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

static int rejects(const cJSON *settings, const char *name) {
    return names_server(settings, REJECTED_SERVERS, name);
}

static int is_rejected(const server_reading *reading, const char *name) {
    const cJSON *settings;
    cJSON_ArrayForEach(settings, reading->own) {
        if (rejects(settings, name)) {
            return 1;
        }
    }
    return rejects(reading->users, name) || rejects(reading->shared, name) || rejects(reading->project, name);
}

static int approves(const cJSON *settings, const char *name) {
    return cJSON_IsTrue(member(settings, "enableAllProjectMcpServers")) || names_server(settings, APPROVED_SERVERS, name);
}

static int is_approved_by_own(const server_reading *reading, const char *name) {
    const cJSON *settings;
    cJSON_ArrayForEach(settings, reading->own) {
        if (approves(settings, name)) {
            return 1;
        }
    }
    return names_server(reading->project, APPROVED_SERVERS, name);
}

/**
 * @implNote As `claude mcp list` of 2.1.358 answers on Linux and Windows. What lies in the project's folder may come with the
 * repository, so none of it counts before a folder is trusted, and what the repository itself brings needs the project's.
 */
static int is_approved(const server_reading *reading, const char *name) {
    return approves(reading->users, name) || (reading->is_project_trusted && approves(reading->shared, name)) ||
           (reading->is_trusted && is_approved_by_own(reading, name));
}

/** @implNote A server of the project comes with the repository, so Claude Code starts it only once the user approved it. */
static const char *state_of(const server_reading *reading, const char *scope, const char *name) {
    int is_projects = strcmp(scope, "project") == 0;
    if (is_projects && is_rejected(reading, name)) {
        return "rejected";
    }
    if (is_projects && !is_approved(reading, name)) {
        return "waits-for-approval";
    }
    return names_server(reading->project, "disabledMcpServers", name) ? "disabled" : "on";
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
    char *at = path_in(folder, ".");
    while (at != NULL) {
        cJSON *file = read_file(reading, path_in(at, PROJECT_SERVERS_FILE));
        add_servers(reading, "project", file);
        cJSON_Delete(file);
        char *above = path_in(at, "..");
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

/** What the settings file at path holds, NULL for nothing and for one that is there and cannot be read, which is noted. */
static cJSON *read_settings_of(server_reading *reading, const char *path) {
    settings_file_state state;
    cJSON *settings = read_settings_file(path, &state);
    int is_unread = state == SETTINGS_FILE_UNREADABLE || state == SETTINGS_FILE_INVALID;
    int is_noted = !is_unread || holds_text(reading->unreadable, path) || add_text_to(reading->unreadable, path);
    reading->is_whole = reading->is_whole && is_noted && state != SETTINGS_FILE_OUT_OF_MEMORY;
    return settings;
}

static int has_users_folder(const claude_place *place) {
    return filled_text(spisor_program_variable(place->environment, CLAUDE_HOME_VARIABLE)) != NULL ||
           spisor_program_user_home(place->environment) != NULL;
}

/** What each of the files of sources holds that is there; NULL when memory runs out. */
static cJSON *read_sources(server_reading *reading, const claude_place *place, int sources) {
    cJSON *files = claude_settings_files(place->environment, place->directory, sources, !IS_WINDOWS);
    cJSON *read = cJSON_CreateArray();
    int is_whole = files != NULL && read != NULL;
    const cJSON *file;
    cJSON_ArrayForEach(file, files) {
        cJSON *settings = read_settings_of(reading, file->valuestring);
        is_whole = (settings == NULL || add_list_item(read, settings)) && is_whole;
    }
    cJSON_Delete(files);
    reading->is_whole = reading->is_whole && is_whole;
    return read;
}

/** What the one file of source holds, NULL for none. */
static cJSON *read_source(server_reading *reading, const claude_place *place, settings_source source) {
    cJSON *read = read_sources(reading, place, source);
    cJSON *settings = cJSON_DetachItemFromArray(read, 0);
    cJSON_Delete(read);
    return settings;
}

static void read_settings(server_reading *reading, const claude_place *place) {
    reading->users = read_source(reading, place, USERS_SETTINGS);
    reading->shared = read_source(reading, place, PROJECTS_SETTINGS);
    reading->own = read_sources(reading, place, LOCAL_SETTINGS);
}

static int trusts(const server_reading *reading, const char *folder) {
    return cJSON_IsTrue(member(project_of(reading, folder), "hasTrustDialogAccepted"));
}

/** Whether the user trusts folder or one above it up to root, the checkout it is in. */
static int is_trusted_up_to(server_reading *reading, const char *folder, const char *root) {
    char *at = path_in(folder, ".");
    int is_trusted = 0;
    while (at != NULL && !(is_trusted = trusts(reading, at)) && !is_same_path(at, root)) {
        char *above = path_in(at, "..");
        spisor_memory_release(at);
        at = above;
    }
    reading->is_whole = reading->is_whole && at != NULL;
    spisor_memory_release(at);
    return is_trusted;
}

/** @implNote Without git Claude Code asks for the folder alone and for none above it. */
static void read_trust(server_reading *reading, const char *folder) {
    int is_out_of_memory = 0;
    char *root = checkout_root(folder, &is_out_of_memory);
    reading->is_whole = reading->is_whole && !is_out_of_memory;
    reading->is_project_trusted = cJSON_IsTrue(member(reading->project, "hasTrustDialogAccepted"));
    reading->is_trusted = reading->is_project_trusted ||
                          (root != NULL && is_trusted_up_to(reading, folder, root));
    spisor_memory_release(root);
}

static void read_all(server_reading *reading, const claude_place *place) {
    char *root = claude_project_folder(place->directory);
    if (root == NULL) {
        reading->is_whole = 0;
        return;
    }
    if (has_users_folder(place)) {
        reading->state = read_file(reading, claude_state_file(place->environment));
    }
    reading->project = project_of(reading, root);
    read_trust(reading, place->directory);
    read_settings(reading, place);
    add_servers(reading, "local", reading->project);
    add_project_servers(reading, place->directory);
    add_servers(reading, "user", reading->state);
    spisor_memory_release(root);
}

/** read_all for the folder place's leads to, which Claude Code goes by. */
static void read_all_behind_links(server_reading *reading, const claude_place *place) {
    char *folder = real_folder(place->directory);
    claude_place real = *place;
    real.directory = folder;
    if (folder == NULL) {
        reading->is_whole = 0;
    } else {
        read_all(reading, &real);
    }
    spisor_memory_release(folder);
}

cJSON *claude_servers(const claude_place *place, cJSON **refusal) {
    char *home = spisor_program_home(place->environment, CLAUDE_HOME_PLACES, CLAUDE_HOME_PLACE_COUNT, refusal);
    if (home == NULL) {
        return NULL;
    }
    spisor_memory_release(home);
    server_reading reading = {.servers = cJSON_CreateArray(), .unreadable = cJSON_CreateArray()};
    reading.is_whole = reading.servers != NULL && reading.unreadable != NULL;
    if (reading.is_whole) {
        read_all_behind_links(&reading, place);
    }
    cJSON *answer = cJSON_CreateObject();
    int is_whole = add_new_item(answer, "servers", reading.servers) & add_new_item(answer, "unreadable", reading.unreadable);
    cJSON_Delete(reading.own);
    cJSON_Delete(reading.shared);
    cJSON_Delete(reading.users);
    cJSON_Delete(reading.state);
    return whole_or_nothing(answer, is_whole && reading.is_whole);
}
