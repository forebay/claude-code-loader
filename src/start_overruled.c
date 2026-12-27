#include "start_overruled.h"

#include <string.h>

#include "claude.h"
#include "environment/settings_layers.h"
#include "said.h"
#include "text.h"

/** What sets a model or a mode: a layer, or NULL for the user's environment, and the variable it does so with, if any. */
typedef struct overruler {
    const char *value;
    const cJSON *layer;
    const char *variable;
    int is_off;
} overruler;

static cJSON *said_of(const overruler *by) {
    cJSON *said = cJSON_CreateObject();
    return whole_or_nothing(said, said != NULL && cJSON_AddStringToObject(said, "value", by->value) != NULL &&
                                      add_setter(said, by->variable, by->layer) &&
                                      cJSON_AddBoolToObject(said, "isOff", by->is_off) != NULL);
}

static int asks_nobody(const char *mode) {
    return strcmp(mode, CLAUDE_AUTO_MODE) == 0 || strcmp(mode, CLAUDE_BYPASS_MODE) == 0;
}

static int may_set_mode(const cJSON *layer, const char *mode) {
    return !is_repositorys_layer(layer) || !asks_nobody(mode);
}

static overruler model_setting(const cJSON *layers, int has_own_login) {
    overruler by = {NULL, NULL, NULL, 0};
    const cJSON *layer;
    cJSON_ArrayForEach(layer, layers) {
        const char *model = json_text(layer, "startModel");
        if (model != NULL && is_setting_layer(layers, layer) && (has_own_login || !is_managed_layer(layer))) {
            by.value = model;
            by.layer = layer;
        }
    }
    return by;
}

static overruler mode_setting(const cJSON *layers) {
    overruler by = {NULL, NULL, NULL, 0};
    const cJSON *layer;
    cJSON_ArrayForEach(layer, layers) {
        const char *mode = json_text(layer, "startMode");
        if (mode != NULL && is_setting_layer(layers, layer) && may_set_mode(layer, mode)) {
            by.value = mode;
            by.layer = layer;
        }
    }
    return by;
}

/** The last of layers that switches mode off, NULL for none. */
static const cJSON *switching_off(const cJSON *layers, const char *mode) {
    const char *off = strcmp(mode, CLAUDE_AUTO_MODE) == 0     ? "isAutoOff"
                      : strcmp(mode, CLAUDE_BYPASS_MODE) == 0 ? "isBypassOff"
                                                              : NULL;
    const cJSON *found = NULL;
    const cJSON *layer;
    cJSON_ArrayForEach(layer, layers) {
        if (off != NULL && is_setting_layer(layers, layer) && cJSON_IsTrue(member(layer, off))) {
            found = layer;
        }
    }
    return found;
}

static int is_overruling(const overruler *by) {
    int is_users_own = by->variable == NULL && by->layer != NULL && is_users_layer(by->layer);
    return by->value != NULL && (by->is_off || !is_users_own);
}

static int add_overruler(cJSON *overruled, const char *name, const overruler *by) {
    return is_overruling(by) ? add_new_item(overruled, name, said_of(by)) : cJSON_AddNullToObject(overruled, name) != NULL;
}

cJSON *start_overruled(const cJSON *environment, const cJSON *layers, int has_own_login) {
    overruler model = {NULL, NULL, CLAUDE_MODEL_VARIABLE, 0};
    model.value = variable_in_force(environment, layers, CLAUDE_MODEL_VARIABLE, &model.layer);
    overruler mode = mode_setting(layers);
    const cJSON *off = mode.value == NULL ? NULL : switching_off(layers, mode.value);
    cJSON *overruled = cJSON_CreateObject();
    if (model.value == NULL) {
        model = model_setting(layers, has_own_login);
    }
    if (off != NULL) {
        mode.layer = off;
        mode.is_off = 1;
    }
    return whole_or_nothing(overruled, overruled != NULL && add_overruler(overruled, "model", &model) &&
                                           add_overruler(overruled, "mode", &mode));
}
