#include "environment/settings_layers.h"

#include <string.h>

#include "claude.h"
#include "cli/refusal.h"
#include "environment/managed_settings.h"
#include "environment/settings_files.h"
#include "front_door.h"
#include "program/environment.h"
#include "settings_file.h"
#include "spisor/allocation.h"
#include "spisor/path.h"
#include "system.h"
#include "text.h"

#define SETTINGS_ARGUMENT "--settings"
#define SETTINGS_ARGUMENT_NAME "the " SETTINGS_ARGUMENT " argument"

static cJSON *unreadable_refusal(const char *name, int is_file) {
    const char *message[] = {name, " cannot be read, and " CLAUDE_LABEL " may still find an address in it and go past "
                             FRONT_DOOR_PLUGIN ", so nothing was started"};
    const char *fix[] = {"make ", name, is_file ? " a file you may read that holds plain JSON" : " plain JSON",
                         ", without a comment, a comma after a last item or a \\u0000, or remove it"};
    char *way_out = joined_text(fix, 4);
    cJSON *refusal = way_out == NULL ? NULL : cli_refusal(message, 2, way_out);
    spisor_memory_release(way_out);
    return refusal;
}

/** Adds the text Claude Code makes of value, a list or an object being none; 0 when memory runs out. */
static int add_variable(cJSON *variables, const cJSON *value) {
    if (cJSON_IsArray(value) || cJSON_IsObject(value)) {
        return 1;
    }
    char *printed = cJSON_IsString(value) ? NULL : cJSON_PrintUnformatted(value);
    const char *text = cJSON_IsString(value) ? value->valuestring : printed;
    int is_added = text != NULL && cJSON_AddStringToObject(variables, value->string, text) != NULL;
    cJSON_free(printed);
    return is_added;
}

/** The variables settings sets, freed; NULL when memory runs out. */
static cJSON *variables_of(const cJSON *settings) {
    cJSON *variables = cJSON_CreateObject();
    const cJSON *set = member(settings, CLAUDE_ENVIRONMENT_SETTING);
    const cJSON *value;
    if (!cJSON_IsObject(set)) {
        return variables;
    }
    cJSON_ArrayForEach(value, set) {
        if (variables != NULL && value->string != NULL && !add_variable(variables, value)) {
            cJSON_Delete(variables);
            return NULL;
        }
    }
    return variables;
}

/** Adds whether settings name a key helper, null when they leave it as it is; 0 when memory runs out. */
static int add_key_helper(cJSON *layer, const cJSON *settings) {
    const char *helper = json_text(settings, CLAUDE_KEY_HELPER_SETTING);
    return (helper == NULL ? cJSON_AddNullToObject(layer, "hasKeyHelper")
                           : cJSON_AddBoolToObject(layer, "hasKeyHelper", helper[0] != '\0')) != NULL;
}

/** Adds what settings, which is freed, sets under name; 0 with *refusal set, or with it NULL when memory runs out. */
static int add_layer(cJSON *layers, const char *name, int is_file, cJSON *settings, settings_file_state state,
                     cJSON **refusal) {
    int is_there = settings != NULL;
    cJSON *variables = state == SETTINGS_FILE_READ ? variables_of(settings) : NULL;
    cJSON *layer = variables == NULL ? NULL : cJSON_CreateObject();
    int is_whole = layer != NULL && cJSON_AddStringToObject(layer, "name", name) != NULL &&
                   cJSON_AddBoolToObject(layer, "isThere", is_there) != NULL &&
                   cJSON_AddBoolToObject(layer, "isPassedOver", 0) != NULL && add_key_helper(layer, settings) &&
                   cJSON_AddItemToObject(layer, "env", variables);
    cJSON_Delete(settings);
    if (state == SETTINGS_FILE_UNREADABLE) {
        *refusal = unreadable_refusal(name, is_file);
    }
    if (is_whole && cJSON_AddItemToArray(layers, layer)) {
        return 1;
    }
    if (layer == NULL || member(layer, "env") == NULL) {
        cJSON_Delete(variables);
    }
    cJSON_Delete(layer);
    return 0;
}

static int add_file(cJSON *layers, const char *path, cJSON **refusal) {
    settings_file_state state;
    cJSON *settings = read_settings_file(path, &state);
    return add_layer(layers, path, 1, settings, state, refusal);
}

static int add_files(cJSON *layers, const claude_session *session, cJSON **refusal) {
    cJSON *files = claude_settings_files(session->environment, session->folder, !IS_WINDOWS);
    int are_added = files != NULL;
    const cJSON *path;
    cJSON_ArrayForEach(path, files) {
        are_added = are_added && add_file(layers, path->valuestring, refusal);
    }
    cJSON_Delete(files);
    return are_added;
}

/** Whether text is JSON to Claude Code and no path, which it tells by the braces around it. */
static int is_json_argument(const char *text) {
    size_t length = strlen(text);
    const char *begin = text + strspn(text, " \t\r\n");
    while (length > 0 && strchr(" \t\r\n", text[length - 1]) != NULL) {
        length--;
    }
    return *begin == '{' && text[length - 1] == '}';
}

static int add_named_file(cJSON *layers, const char *folder, const char *name, cJSON **refusal) {
    const char *segments[2] = {folder, name};
    char *path = spisor_path_is_absolute(IS_WINDOWS, name) ? spisor_memory_duplicate_text(name)
                                                           : spisor_path_join(IS_WINDOWS, segments, 2);
    int is_added = path != NULL && add_file(layers, path, refusal);
    spisor_memory_release(path);
    return is_added;
}

static int add_argument(cJSON *layers, const char *folder, const char *value, cJSON **refusal) {
    settings_file_state state = SETTINGS_FILE_READ;
    if (value[0] == '\0') {
        return add_layer(layers, SETTINGS_ARGUMENT_NAME, 0, NULL, state, refusal);
    }
    if (!is_json_argument(value)) {
        return add_named_file(layers, folder, value, refusal);
    }
    cJSON *settings = parse_settings_json((const uint8_t *)value, strlen(value), &state);
    return add_layer(layers, SETTINGS_ARGUMENT_NAME, 0, settings, state, refusal);
}

/** What the argument at index gives to `--settings`, in either spelling; NULL for nothing. */
static const char *settings_argument(const claude_session *session, size_t index) {
    const char *argument = session->arguments[index];
    size_t length = strlen(SETTINGS_ARGUMENT);
    if (strncmp(argument, SETTINGS_ARGUMENT, length) != 0) {
        return NULL;
    }
    if (argument[length] == '=') {
        return argument + length + 1;
    }
    return argument[length] == '\0' && index + 1 < session->argument_count ? session->arguments[index + 1] : NULL;
}

static void pass_over(cJSON *layers, int index) {
    cJSON_SetBoolValue(cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(layers, index), "isPassedOver"), 1);
}

/** @implNote Claude Code goes by the last one alone. */
static int add_arguments(cJSON *layers, const claude_session *session, cJSON **refusal) {
    int first = cJSON_GetArraySize(layers);
    for (size_t index = 0; index < session->argument_count; index++) {
        const char *value = settings_argument(session, index);
        if (value == NULL) {
            continue;
        }
        if (!add_argument(layers, session->folder, value, refusal)) {
            return 0;
        }
        int added = cJSON_GetArraySize(layers) - 1;
        if (added > first) {
            pass_over(layers, added - 1);
        }
    }
    return 1;
}

static int add_registry_value(cJSON *layers, const managed_registry_key *key, cJSON **refusal) {
    settings_file_state state;
    cJSON *settings = read_managed_registry(key, &state);
    return add_layer(layers, key->name == NULL ? "" : key->name, 0, settings, state, refusal);
}

static int add_managed_files(cJSON *layers, const char *folder, cJSON **refusal) {
    settings_file_state state;
    cJSON *files = managed_settings_files(folder, &state);
    int are_added = files != NULL;
    const cJSON *path;
    if (state == SETTINGS_FILE_UNREADABLE) {
        *refusal = unreadable_refusal(folder, 1);
    }
    cJSON_ArrayForEach(path, files) {
        are_added = are_added && add_file(layers, path->valuestring, refusal);
    }
    cJSON_Delete(files);
    return are_added;
}

static int is_any_there_after(const cJSON *layers, int index) {
    for (int after = index + 1; after < cJSON_GetArraySize(layers); after++) {
        if (cJSON_IsTrue(member(cJSON_GetArrayItem(layers, after), "isThere"))) {
            return 1;
        }
    }
    return 0;
}

static int add_managed(cJSON *layers, const managed_place *managed, cJSON **refusal) {
    int users = cJSON_GetArraySize(layers);
    int are_added = add_registry_value(layers, &managed->user_key, refusal) &&
                    (managed->folder == NULL || add_managed_files(layers, managed->folder, refusal)) &&
                    add_registry_value(layers, &managed->machine_key, refusal);
    if (are_added && is_any_there_after(layers, users)) {
        pass_over(layers, users);
    }
    return are_added;
}

cJSON *claude_settings_layers(const claude_session *session, cJSON **refusal) {
    cJSON *layers = cJSON_CreateArray();
    *refusal = NULL;
    if (layers != NULL && add_files(layers, session, refusal) && add_arguments(layers, session, refusal) &&
        add_managed(layers, &session->managed, refusal)) {
        return layers;
    }
    cJSON_Delete(layers);
    return NULL;
}

/** Sets over environment what variables hold of a login, an emptied one too; 0 when memory runs out. */
static int set_logins(cJSON *environment, const cJSON *variables) {
    static const char *const LOGINS[] = {CLAUDE_KEY_VARIABLE, CLAUDE_LOGIN_TOKEN_VARIABLE, CLAUDE_TOKEN_VARIABLE};
    for (size_t index = 0; index < sizeof LOGINS / sizeof *LOGINS; index++) {
        const char *value = spisor_program_variable(variables, LOGINS[index]);
        if (value != NULL && !spisor_program_set_variable(environment, LOGINS[index], value)) {
            return 0;
        }
    }
    return 1;
}

cJSON *environment_with_logins_of(const cJSON *environment, const cJSON *layers) {
    cJSON *whole = cJSON_Duplicate(environment, 1);
    const cJSON *layer;
    cJSON_ArrayForEach(layer, layers) {
        if (whole != NULL && !cJSON_IsTrue(member(layer, "isPassedOver")) && !set_logins(whole, member(layer, "env"))) {
            cJSON_Delete(whole);
            return NULL;
        }
    }
    return whole;
}

int has_key_helper(const cJSON *layers) {
    int has_helper = 0;
    const cJSON *layer;
    cJSON_ArrayForEach(layer, layers) {
        const cJSON *named = member(layer, "hasKeyHelper");
        if (!cJSON_IsTrue(member(layer, "isPassedOver")) && cJSON_IsBool(named)) {
            has_helper = cJSON_IsTrue(named);
        }
    }
    return has_helper;
}

const char *token_emptied_by(const cJSON *layers) {
    const char *name = NULL;
    const cJSON *layer;
    cJSON_ArrayForEach(layer, layers) {
        const char *token = spisor_program_variable(member(layer, "env"), CLAUDE_TOKEN_VARIABLE);
        if (!cJSON_IsTrue(member(layer, "isPassedOver")) && token != NULL) {
            name = is_blank(token) ? json_text(layer, "name") : NULL;
        }
    }
    return name;
}
