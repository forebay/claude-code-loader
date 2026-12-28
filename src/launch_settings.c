#include "launch_settings.h"

#include "cli/refusal.h"
#include "front_door.h"
#include "loader_id.h"
#include "nothing_started.h"
#include "program/service_refusal.h"
#include "spisor/allocation.h"
#include "spisor/json_file.h"
#include "spisor/json_value.h"
#include "text.h"

static int read_own(const settings_sources *sources, cJSON **own, cJSON **refusal) {
    const runtime_settings_definition *service = sources->settings;
    runtime_settings_scope scope = {sizeof scope, sources->home, NULL, sources->portable};
    spisor_value_tree held = SPISOR_INIT(spisor_value_tree);
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    spisor_status status = service->all(service->context, &scope, &held, &why);
    if (status == SPISOR_OK) {
        status = spisor_json_of_value(&held.root, own);
    }
    *refusal = status == SPISOR_OK ? NULL : spisor_program_service_refusal(LOADER_COMMAND, status, &why);
    service->release_tree(service->context, &held);
    service->release_refusal(service->context, &why);
    return status == SPISOR_OK;
}

static cJSON *read_manifest(const char *path, cJSON **refusal) {
    spisor_json_file_state state = SPISOR_JSON_FILE_ABSENT;
    cJSON *manifest = path == NULL ? NULL : spisor_read_json_file(path, &state);
    if (manifest == NULL && state != SPISOR_JSON_FILE_OUT_OF_MEMORY) {
        const char *parts[3] = {"the description of " FRONT_DOOR_PLUGIN " cannot be read", path == NULL ? "" : " at ",
                                path == NULL ? "" : path};
        char *message = spisor_joined_text(parts, 3);
        const char *whole[2] = {message, NOTHING_STARTED};
        *refusal = message == NULL ? NULL : cli_refusal(whole, 2, "install " FRONT_DOOR_PLUGIN " again");
        spisor_memory_release(message);
    }
    return manifest;
}

/** The tree of what manifest holds under name, empty for nothing; 0 when memory runs out. */
static int read_member(const cJSON *manifest, const char *name, spisor_value_tree *tree) {
    const cJSON *held = member(manifest, name);
    return held == NULL || spisor_value_of_json(held, tree) == SPISOR_OK;
}

static spisor_status read_setting(const runtime_config_definition *config, const runtime_config_plugin *plugin,
                                  const char *key, cJSON **value, spisor_refusal *why) {
    runtime_config_get_argument argument = {sizeof argument, key};
    spisor_value_tree held = SPISOR_INIT(spisor_value_tree);
    spisor_status status = config->get(config->context, plugin, &argument, &held, why);
    if (status == SPISOR_OK) {
        status = spisor_json_of_value(&held.root, value);
    }
    config->release_tree(config->context, &held);
    return status == SPISOR_NONE ? SPISOR_OK : status;
}

static spisor_status read_upstream(const runtime_config_definition *config, const runtime_config_plugin *plugin,
                                   char **upstream, spisor_refusal *why) {
    cJSON *value = NULL;
    spisor_status status = read_setting(config, plugin, FRONT_DOOR_UPSTREAM_SETTING, &value, why);
    if (cJSON_IsString(value)) {
        *upstream = spisor_memory_duplicate_text(value->valuestring);
        status = *upstream == NULL ? SPISOR_OUT_OF_MEMORY : status;
    }
    cJSON_Delete(value);
    return status;
}

static spisor_status read_doubt(const runtime_config_definition *config, const runtime_config_plugin *plugin, char **doubt,
                                spisor_refusal *why) {
    runtime_config_get_argument argument = {sizeof argument, FRONT_DOOR_MODEL_MAP_SETTING};
    runtime_config_note_answer note = SPISOR_INIT(runtime_config_note_answer);
    spisor_status status = config->note(config->context, plugin, &argument, &note, why);
    if (status == SPISOR_OK && note.note != NULL) {
        const char *parts[3] = {FRONT_DOOR_MODEL_MAP, ": ", note.note};
        *doubt = spisor_joined_text(parts, 3);
        status = *doubt == NULL ? SPISOR_OUT_OF_MEMORY : SPISOR_OK;
    }
    config->release_note_answer(config->context, &note);
    return status == SPISOR_NONE ? SPISOR_OK : status;
}

static spisor_status read_choices(const runtime_config_definition *config, const runtime_config_plugin *plugin,
                                  launch_settings *settings, spisor_refusal *why) {
    spisor_status status = read_setting(config, plugin, FRONT_DOOR_MODEL_MAP_SETTING, &settings->map, why);
    status = status == SPISOR_OK ? read_doubt(config, plugin, &settings->doubt, why) : status;
    return status == SPISOR_OK ? read_upstream(config, plugin, &settings->upstream, why) : status;
}

/** Reads the front door's settings, declared in manifest. */
static int read_front_door(const settings_sources *sources, const cJSON *manifest, launch_settings *settings, cJSON **refusal) {
    static const runtime_setting_declaration MAP = {.key = FRONT_DOOR_MODEL_MAP_SETTING, .type = "structured",
                                                    .layer = RUNTIME_SETTINGS_LAYER_PORTABLE, .remembered = 1};
    const runtime_config_definition *config = sources->config;
    spisor_value_tree defaults = SPISOR_INIT(spisor_value_tree);
    spisor_value_tree access = SPISOR_INIT(spisor_value_tree);
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    int is_known = read_member(manifest, "config", &defaults) && read_member(manifest, "access", &access);
    runtime_config_plugin plugin = {.size = sizeof plugin, .home = sources->home, .portable = sources->portable,
                                    .plugin = FRONT_DOOR_PLUGIN, .config = member(manifest, "config") == NULL ? NULL : &defaults.root,
                                    .settings = &MAP, .setting_count = 1,
                                    .access = member(manifest, "access") == NULL ? NULL : &access.root};
    spisor_status status = is_known ? read_choices(config, &plugin, settings, &why) : SPISOR_OUT_OF_MEMORY;
    *refusal = status == SPISOR_OK ? NULL : spisor_program_service_refusal(LOADER_COMMAND, status, &why);
    config->release_refusal(config->context, &why);
    spisor_value_release(&defaults);
    spisor_value_release(&access);
    return status == SPISOR_OK;
}

int launch_settings_read(const settings_sources *sources, const char *manifest, launch_settings *settings, cJSON **refusal) {
    *settings = (launch_settings){NULL, NULL, NULL, NULL};
    *refusal = NULL;
    cJSON *described = read_manifest(manifest, refusal);
    int is_read = described != NULL && read_own(sources, &settings->own, refusal) &&
                  read_front_door(sources, described, settings, refusal);
    cJSON_Delete(described);
    return is_read;
}

void launch_settings_end(launch_settings *settings) {
    cJSON_Delete(settings->own);
    cJSON_Delete(settings->map);
    spisor_memory_release(settings->upstream);
    spisor_memory_release(settings->doubt);
}
