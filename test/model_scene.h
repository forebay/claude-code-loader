#ifndef MODEL_SCENE_H
#define MODEL_SCENE_H

/**
 * @file
 * The user's choice of models as a page reads it, over the real `forebay.flow` and the real `config`. A test names the
 * folder of its own that holds the settings, MODEL_SCENE_FOLDER, before it includes this, as tests run side by side.
 */

#include <stdio.h>
#include <string.h>

#include "check.h"
#include "model_choices.h"
#include "spisor/file.h"
#include "spisor/json_value.h"
#include "text.h"

#define HOME SCRATCH_PATH "/" MODEL_SCENE_FOLDER "/home"
#define PORTABLE SCRATCH_PATH "/" MODEL_SCENE_FOLDER "/portable"
#define SETTINGS PORTABLE "/plugins/claude-code-proxy/config.json"
#define SETTINGS_FOLDER PORTABLE "/plugins/claude-code-proxy"
#define DEFAULTS                                                                                                      \
    "{\"defaults\": {\"routing\": {\"tierSourceProvider\": \"claude-code-provider\", \"tierOrder\": [\"opus\", \"sonnet\", " \
    "\"haiku\", \"fable\"], \"tierFallback\": [\"opus\", \"sonnet\", \"haiku\"], \"tierRegex\": \"^claude-([a-z]+)-\\\\d\", "  \
    "\"nativeModelPattern\": \"^claude-\", \"defaultContext\": 0, \"defaultOutput\": 64000}}}"
#define PROVIDERS                                                                                                     \
    "[{\"name\": \"one\", \"models\": [{\"id\": \"big\", \"name\": \"Big One\"}, {\"id\": \"small\", \"name\": \"Small One\"}]}, " \
    "{\"name\": \"two\", \"models\": [{\"id\": \"other\"}]}]"
#define BIG "{\"provider\": \"one\", \"model\": \"big\"}"
#define SMALL "{\"provider\": \"one\", \"model\": \"small\"}"
#define GONE "{\"provider\": \"one\", \"model\": \"old\", \"name\": \"Old One\"}"
#define LOGIN "{\"ownLogin\": true}"
#define MAP(slots) "{\"routing\": {\"modelMap\": {" slots "}}}"

static spisor_value_tree defaults = SPISOR_INIT(spisor_value_tree);

static inline runtime_config_plugin front_door_plugin(void) {
    static runtime_setting_declaration map = {.key = "routing.modelMap", .type = "structured",
                                              .layer = RUNTIME_SETTINGS_LAYER_PORTABLE, .remembered = 1};
    return (runtime_config_plugin){.size = sizeof(runtime_config_plugin), .home = HOME, .portable = PORTABLE,
                                   .plugin = "claude-code-proxy", .config = &defaults.root, .settings = &map, .setting_count = 1};
}

typedef struct scene {
    runtime_config_plugin plugin;
    cJSON *providers;
    model_place place;
} scene;

static inline void set_settings(const char *stored) {
    (void)remove(SETTINGS);
    CHECK(spisor_make_directories(SETTINGS_FOLDER) == SPISOR_OK);
    if (stored != NULL) {
        CHECK(spisor_replace_file(SETTINGS, (const uint8_t *)stored, strlen(stored)) == SPISOR_OK);
    }
}

/** A scene whose front door has stored in its settings, NULL for no file. */
static inline void open_scene(scene *opened, const char *stored, const char *providers, int has_own_login) {
    set_settings(stored);
    (void)remove(PORTABLE "/settings.json");
    opened->plugin = front_door_plugin();
    opened->providers = cJSON_Parse(providers);
    opened->place = (model_place){forebay_routing_definition_of(), runtime_config_definition_of(), &opened->plugin,
                                  opened->providers, has_own_login};
}

static inline cJSON *choices_of(scene *opened) {
    cJSON *refusal = NULL;
    cJSON *choices = model_choices(&opened->place, &refusal);
    check_text(refusal == NULL ? "read" : json_text(refusal, "message"), "read", "choices");
    CHECK(choices != NULL);
    cJSON_Delete(refusal);
    return choices;
}

static inline const cJSON *slot_of(const cJSON *choices, const char *name) {
    const cJSON *slot;
    cJSON_ArrayForEach(slot, member(choices, "slots")) {
        if (strcmp(json_text(slot, "name"), name) == 0) {
            return slot;
        }
    }
    return NULL;
}

static inline void close_scene(scene *opened, cJSON *choices) {
    cJSON_Delete(choices);
    cJSON_Delete(opened->providers);
}

/** Fills defaults, for spisor_value_release, from what is answered, which is freed after it. */
static inline cJSON *declare_defaults(void) {
    cJSON *declared = cJSON_Parse(DEFAULTS);
    CHECK(spisor_value_of_json(declared, &defaults) == SPISOR_OK);
    return declared;
}

#endif
