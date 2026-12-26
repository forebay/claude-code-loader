#include "environment/models.h"

#include <string.h>

#include "environment/lines.h"
#include "spisor/allocation.h"
#include "model_map/model_map.h"
#include "text.h"

#define TIER_PLACEHOLDER "{{TIER}}"
#define DEFAULT_SLOT "default"

/** What a map is handed with: the names of the variables, where they and what is learned go, and where warnings do. */
typedef struct map_reading {
    const cJSON *names;
    cJSON *models;
    mapped_models *mapped;
    cJSON *claimed;
    cJSON *warnings;
} map_reading;

/** Adds one warning about the map, `problem` after the setting it is in; 0 when memory runs out. */
static int warn(const map_reading *reading, const char *slot, const char *problem) {
    const char *parts[4] = {"the model map in " MODEL_MAP_PLACE, slot == NULL ? "" : ", tier ", slot == NULL ? "" : slot, problem};
    return add_line(reading->warnings, parts, 4);
}

static int is_ascii_word_character(char character) {
    return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
           (character >= '0' && character <= '9') || character == '_';
}

static int is_tier_name(const char *tier) {
    if (*tier == '\0') {
        return 0;
    }
    for (; *tier != '\0'; tier++) {
        if (!is_ascii_word_character(*tier)) {
            return 0;
        }
    }
    return 1;
}

char *tier_variable(const char *name_template, const char *tier) {
    size_t placeholder_length = strlen(TIER_PLACEHOLDER);
    size_t tier_length = strlen(tier);
    size_t count = 0;
    for (const char *at = strstr(name_template, TIER_PLACEHOLDER); at != NULL;
         at = strstr(at + placeholder_length, TIER_PLACEHOLDER)) {
        count++;
    }
    char *name = spisor_memory_allocate(strlen(name_template) - count * placeholder_length + count * tier_length + 1);
    char *written = name;
    const char *rest = name_template;
    if (name == NULL) {
        return NULL;
    }
    for (const char *at = strstr(rest, TIER_PLACEHOLDER); at != NULL; at = strstr(rest, TIER_PLACEHOLDER)) {
        memcpy(written, rest, (size_t)(at - rest));
        written += at - rest;
        for (size_t index = 0; index < tier_length; index++) {
            *written++ = tier[index] >= 'a' && tier[index] <= 'z' ? (char)(tier[index] - 'a' + 'A') : tier[index];
        }
        rest = at + placeholder_length;
    }
    strcpy(written, rest);
    return name;
}

/** The variable name_template names for slot, the default slot's name as it stands; NULL for no template or no memory. */
static char *variable_for(const char *name_template, const char *slot) {
    if (name_template == NULL) {
        return NULL;
    }
    return slot == NULL ? spisor_memory_duplicate_text(name_template) : tier_variable(name_template, slot);
}

static int is_claimed(const map_reading *reading, const char *name) {
    return name != NULL && member(reading->claimed, name) != NULL;
}

static int set_variable(const map_reading *reading, const char *name, const char *value) {
    return name == NULL || (cJSON_AddStringToObject(reading->models, name, value) != NULL &&
                            cJSON_AddTrueToObject(reading->claimed, name) != NULL);
}

/**
 * Hands one slot: the name it is `asked` by, under the tier's first variable or, for the default slot (slot NULL), under
 * `model`, and its primary's name to show under the tier's second; or a warning when its value cannot be sent or a variable it names is already set. 0 when memory runs out.
 */
static int hand_primary(const map_reading *reading, const char *slot, const char *asked, const cJSON *primary) {
    const char *model = json_text(primary, "model");
    const char *stored_name = json_text(primary, "name");
    const char *name = stored_name != NULL && stored_name[0] != '\0' ? stored_name : model;
    char *model_variable = variable_for(json_text(reading->names, slot == NULL ? "model" : "tierModel"), slot);
    char *name_variable = slot == NULL ? NULL : variable_for(json_text(reading->names, "tierModelName"), slot);
    int handed;
    if (!is_sendable_text(model) || (name_variable != NULL && !is_sendable_text(name))) {
        handed = warn(reading, asked, " holds a model or name with a control character or a space at either end, "
                                      "so it was skipped");
    } else if (is_claimed(reading, model_variable) || is_claimed(reading, name_variable)) {
        handed = warn(reading, asked, " names a variable an earlier tier already set, so it was skipped");
    } else {
        handed = set_variable(reading, model_variable, asked) && set_variable(reading, name_variable, name) &&
                 cJSON_AddStringToObject(reading->mapped->primaries, asked, model) != NULL;
    }
    spisor_memory_release(name_variable);
    spisor_memory_release(model_variable);
    return handed;
}

/** Adds the model id of every entry of chain that can be sent to the mapped ones, each once; 0 when memory runs out. */
static int note_mapped(const map_reading *reading, const cJSON *chain) {
    const cJSON *entry;
    cJSON_ArrayForEach(entry, chain) {
        const char *model = forebay_model_map_is_own_login(entry) ? NULL : json_text(entry, "model");
        if (model != NULL && is_sendable_text(model) && !holds_text(reading->mapped->ids, model) &&
            !add_text_to(reading->mapped->ids, model)) {
            return 0;
        }
    }
    return 1;
}

/** Notes the slot of chain, which holds the application's own login, with the models beside it; 0 when memory runs out. */
static int note_own_login(const map_reading *reading, const cJSON *chain) {
    cJSON *beside = cJSON_AddArrayToObject(reading->mapped->own_login, chain->string);
    const cJSON *entry;
    cJSON_ArrayForEach(entry, chain) {
        const char *model = forebay_model_map_is_own_login(entry) ? NULL : json_text(entry, "model");
        if (model != NULL && is_sendable_text(model) && !add_text_to(beside, model)) {
            return 0;
        }
    }
    return beside != NULL;
}

/** Hands one slot of the map, or warns why it was skipped; 0 when memory runs out. */
static int hand_slot(const map_reading *reading, const cJSON *chain) {
    int is_default = strcmp(chain->string, DEFAULT_SLOT) == 0;
    const cJSON *primary = forebay_model_map_primary(chain);
    if (!is_default && !is_tier_name(chain->string)) {
        return warn(reading, chain->string, " is not letters, digits and _ alone, so it was skipped");
    }
    if (!forebay_model_map_is_chain(chain)) {
        return warn(reading, chain->string, " holds no list of {provider, model, name}, so it was skipped");
    }
    if (forebay_model_map_holds_own_login(chain)) {
        return note_mapped(reading, chain) && note_own_login(reading, chain);
    }
    return note_mapped(reading, chain) &&
           (primary == NULL || hand_primary(reading, is_default ? NULL : chain->string, chain->string, primary));
}

/** Hands every slot of the stored map, the default last; 0 when memory runs out. */
static int hand_map(const map_reading *reading, const cJSON *map) {
    const cJSON *chain;
    if (map == NULL) {
        return 1;
    }
    if (!cJSON_IsObject(map)) {
        return warn(reading, NULL, " holds no object of tiers to lists of models, so no models were handed");
    }
    cJSON_ArrayForEach(chain, map) {
        if (strcmp(chain->string, DEFAULT_SLOT) != 0 && !hand_slot(reading, chain)) {
            return 0;
        }
    }
    chain = member(map, DEFAULT_SLOT);
    return chain == NULL || hand_slot(reading, chain);
}

int mapped_models_init(mapped_models *mapped) {
    *mapped = (mapped_models){cJSON_CreateArray(), cJSON_CreateObject(), cJSON_CreateObject()};
    return mapped->ids != NULL && mapped->primaries != NULL && mapped->own_login != NULL;
}

void mapped_models_end(mapped_models *mapped) {
    cJSON_Delete(mapped->ids);
    cJSON_Delete(mapped->primaries);
    cJSON_Delete(mapped->own_login);
}

const char *fallback_slot(const mapped_models *mapped, const cJSON *tiers) {
    const cJSON *primary = member(mapped->primaries, DEFAULT_SLOT);
    const cJSON *tier;
    cJSON_ArrayForEach(tier, tiers) {
        primary = primary == NULL ? member(mapped->primaries, tier->valuestring) : primary;
    }
    primary = primary == NULL ? mapped->primaries->child : primary;
    return primary == NULL ? NULL : primary->string;
}

const char *fallback_model(const mapped_models *mapped, const cJSON *tiers) {
    const char *slot = fallback_slot(mapped, tiers);
    return slot == NULL ? cJSON_GetStringValue(mapped->ids->child) : json_text(mapped->primaries, slot);
}

int hand_models(const cJSON *map, const cJSON *names, cJSON *models, mapped_models *mapped, cJSON *warnings) {
    map_reading reading = {names, models, mapped, cJSON_CreateObject(), warnings};
    int handed = reading.claimed != NULL && hand_map(&reading, map);
    cJSON_Delete(reading.claimed);
    return handed;
}
