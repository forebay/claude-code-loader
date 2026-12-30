#include "servers.h"

#include <string.h>

#include "checkout.h"
#include "claude.h"
#include "environment/settings_layers.h"
#include "find_claude.h"
#include "own_login.h"
#include "path_in.h"
#include "program/environment.h"
#include "real_folder.h"
#include "said.h"
#include "server_address.h"
#include "server_sign_in.h"
#include "spisor/allocation.h"
#include "spisor/json_file.h"
#include "spisor/path.h"
#include "system.h"
#include "text.h"
#include "visible_text.h"

#define PROJECT_SERVERS_FILE ".mcp.json"

/**
 * What is read of the files, and what is made of it; is_whole is 0 once memory ran out. `layers` are the settings
 * Claude Code reads (settings_layers.h), NULL with `refusal` set when one of them cannot be read.
 * `is_project_trusted` is whether the folder the project is filed under is trusted, `is_trusted` whether that or one between
 * it and the folder Claude Code is started in is.
 */
typedef struct server_reading {
    const char *binary;
    const cJSON *environment;
    cJSON *state;
    const cJSON *project;
    int is_project_trusted;
    int is_trusted;
    cJSON *layers;
    cJSON *refusal;
    cJSON *servers;
    cJSON *entries;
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

static int is_rejected(const server_reading *reading, const char *name) {
    const cJSON *layer;
    cJSON_ArrayForEach(layer, reading->layers) {
        if (is_setting_layer(reading->layers, layer) && names_server(layer, CLAUDE_REJECTED_SERVERS_SETTING, name)) {
            return 1;
        }
    }
    return names_server(reading->project, CLAUDE_REJECTED_SERVERS_SETTING, name);
}

/** Whether layer may approve anything: what lies in the project's folder may come with the repository, which needs trust. */
static int may_approve(const server_reading *reading, const cJSON *layer) {
    return is_setting_layer(reading->layers, layer) && (!is_shared_layer(layer) || reading->is_project_trusted) &&
           (!is_local_layer(layer) || reading->is_trusted);
}

/** @implNote Where the project is trusted the last of the settings to say it decides, elsewhere each that may by itself. */
static int are_all_approved(const server_reading *reading) {
    int are_approved = 0;
    const cJSON *layer;
    cJSON_ArrayForEach(layer, reading->layers) {
        const cJSON *all = member(layer, CLAUDE_ALL_SERVERS_SETTING);
        if (may_approve(reading, layer) && cJSON_IsBool(all)) {
            are_approved = cJSON_IsTrue(all) || (are_approved && !reading->is_project_trusted);
        }
    }
    return are_approved;
}

/** @implNote As `claude mcp list` of 2.1.358 answers on Linux and Windows. */
static int is_approved(const server_reading *reading, const char *name) {
    const cJSON *layer;
    cJSON_ArrayForEach(layer, reading->layers) {
        if (may_approve(reading, layer) && names_server(layer, CLAUDE_APPROVED_SERVERS_SETTING, name)) {
            return 1;
        }
    }
    return are_all_approved(reading) ||
           (reading->is_trusted && names_server(reading->project, CLAUDE_APPROVED_SERVERS_SETTING, name));
}

/** @implNote A server of the project comes with the repository, so Claude Code starts it only once the user approved it. */
static const char *state_of(const server_reading *reading, const char *scope, const char *name) {
    int is_projects = strcmp(scope, "project") == 0;
    if (is_projects && reading->refusal != NULL) {
        return "not-known";
    }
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

/** Adds whether server can be signed in to and, when only its name is in the way, why not; 0 when memory runs out. */
static int add_sign_in(cJSON *read, const server_reading *reading, const cJSON *server) {
    int has_sign_in = json_text(server, "url") != NULL;
    cJSON *refusal = NULL;
    cJSON *command = has_sign_in ? server_sign_in(reading->binary, reading->environment, server->string, &refusal) : NULL;
    int is_whole = (!has_sign_in || command != NULL || refusal != NULL) &&
                   cJSON_AddBoolToObject(read, "canSignIn", command != NULL) != NULL;
    cJSON_Delete(command);
    return add_new_item(read, "signInRefusal", refusal == NULL ? cJSON_CreateNull() : refusal) && is_whole;
}

static cJSON *read_server(const server_reading *reading, const char *scope, const cJSON *server) {
    cJSON *read = cJSON_CreateObject();
    char *address = server_address(server);
    int is_whole = read != NULL && address != NULL && cJSON_AddStringToObject(read, "id", server->string) != NULL &&
                   add_visible(read, "name", server->string) &&
                   cJSON_AddStringToObject(read, "scope", scope) != NULL &&
                   add_visible(read, "kind", kind_of(server)) &&
                   add_visible(read, "address", address) &&
                   cJSON_AddStringToObject(read, "state", state_of(reading, scope, server->string)) != NULL &&
                   add_sign_in(read, reading, server);
    spisor_memory_release(address);
    return whole_or_nothing(read, is_whole);
}

/** What scope has of server, whole, to tell it from any other entry. */
static cJSON *read_entry(const server_reading *reading, const char *scope, const cJSON *server) {
    cJSON *read = cJSON_CreateObject();
    int is_whole = read != NULL && cJSON_AddStringToObject(read, "id", server->string) != NULL &&
                   cJSON_AddStringToObject(read, "scope", scope) != NULL &&
                   cJSON_AddStringToObject(read, "state", state_of(reading, scope, server->string)) != NULL &&
                   add_new_item(read, "entry", cJSON_Duplicate(server, 1));
    return whole_or_nothing(read, is_whole);
}

static int is_among(const cJSON *servers, const char *id) {
    const cJSON *server;
    cJSON_ArrayForEach(server, servers) {
        if (strcmp(json_text(server, "id"), id) == 0) {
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
            reading->is_whole = add_list_item(reading->servers, read_server(reading, scope, server)) &&
                                add_list_item(reading->entries, read_entry(reading, scope, server));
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

static void read_all(server_reading *reading, const claude_session *session) {
    char *root = claude_project_folder(session->folder);
    if (root == NULL) {
        reading->is_whole = 0;
        return;
    }
    char *state_file = NULL;
    reading->is_whole = reading->is_whole && claude_state_file(session->environment, &state_file);
    if (state_file != NULL) {
        reading->state = read_file(reading, state_file);
    }
    reading->project = project_of(reading, root);
    read_trust(reading, session->folder);
    reading->layers = claude_settings_layers(session, &reading->refusal);
    reading->is_whole = reading->is_whole && (reading->layers != NULL || reading->refusal != NULL);
    add_servers(reading, "local", reading->project);
    add_project_servers(reading, session->folder);
    add_servers(reading, "user", reading->state);
    spisor_memory_release(root);
}

/** read_all for the folder session's leads to, which Claude Code goes by. */
static void read_all_behind_links(server_reading *reading, const claude_session *session) {
    char *folder = real_folder(session->folder);
    claude_session real = *session;
    real.folder = folder;
    if (folder == NULL) {
        reading->is_whole = 0;
    } else {
        read_all(reading, &real);
    }
    spisor_memory_release(folder);
}

cJSON *claude_servers(const claude_session *session, const char *binary, cJSON **entries, cJSON **refusal) {
    char *home = spisor_program_home(session->environment, CLAUDE_HOME_PLACES, CLAUDE_HOME_PLACE_COUNT, refusal);
    if (home == NULL) {
        return NULL;
    }
    spisor_memory_release(home);
    server_reading reading = {.binary = binary, .environment = session->environment, .servers = cJSON_CreateArray(),
                              .entries = cJSON_CreateArray(), .unreadable = cJSON_CreateArray()};
    reading.is_whole = reading.servers != NULL && reading.entries != NULL && reading.unreadable != NULL;
    if (reading.is_whole) {
        read_all_behind_links(&reading, session);
    }
    cJSON *answer = cJSON_CreateObject();
    int is_whole = add_new_item(answer, "servers", reading.servers) & add_new_item(answer, "unreadable", reading.unreadable) &
                   add_new_item(answer, "refusal", reading.refusal == NULL ? cJSON_CreateNull() : reading.refusal);
    cJSON_Delete(reading.layers);
    cJSON_Delete(reading.state);
    is_whole = is_whole && reading.is_whole;
    if (is_whole && entries != NULL) {
        *entries = reading.entries;
    } else {
        cJSON_Delete(reading.entries);
    }
    return whole_or_nothing(answer, is_whole);
}
