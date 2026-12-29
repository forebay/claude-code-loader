#include "environment/models.h"

#include <ctype.h>
#include <string.h>

#include "claude.h"
#include "environment/lines.h"
#include "environment/listing.h"
#include "front_door.h"
#include "model_map/model_map.h"
#include "spisor/allocation.h"
#include "text.h"

#define DEFAULT_SLOT "default"

/** Where the variables of a map, what is learned of it and the warnings go. */
typedef struct map_reading {
    cJSON *models;
    mapped_models *mapped;
    cJSON *seen;
    cJSON *warnings;
} map_reading;

/** Adds one warning about the map, `problem` after the setting it is in; 0 when memory runs out. */
static int warn(const map_reading *reading, const char *slot, const char *problem) {
    const char *parts[4] = {"the model map in " FRONT_DOOR_MODEL_MAP, slot == NULL ? "" : ", tier ",
                            slot == NULL ? "" : slot, problem};
    return add_line(reading->warnings, parts, 4);
}

/** Whether slot is the one called name, in any case, as the front door takes it. */
static int is_slot(const char *slot, const char *name) {
    while (*name != '\0' && tolower((unsigned char)*slot) == *name) {
        slot++;
        name++;
    }
    return *name == '\0' && *slot == '\0';
}

static int is_default_slot(const cJSON *chain) {
    return is_slot(chain->string, DEFAULT_SLOT);
}

/** The tier slot names, whatever its case; NULL for none of Claude Code's. */
static const claude_tier *tier_of(const char *slot) {
    for (size_t index = 0; index < CLAUDE_TIER_COUNT; index++) {
        if (is_slot(slot, CLAUDE_TIERS[index].name)) {
            return &CLAUDE_TIERS[index];
        }
    }
    return NULL;
}

/** `<provider>:<model>` of entry, a model of a provider, to be freed; NULL when memory runs out. */
static char *full_id(const cJSON *entry) {
    const char *parts[3] = {json_text(entry, "provider"), ":", json_text(entry, "model")};
    return spisor_joined_text(parts, 3);
}

/** Whether entry names a model of a provider that can be sent. */
static int is_model(const cJSON *entry) {
    const char *model = forebay_model_map_is_own_login(entry) ? NULL : json_text(entry, "model");
    return model != NULL && is_sendable_text(model);
}

/** Notes entry's model as the first of slot; 0 when memory runs out. */
static int note_primary(const map_reading *reading, const char *slot, const cJSON *entry) {
    char *id = full_id(entry);
    int noted = id != NULL && cJSON_AddStringToObject(reading->mapped->primaries, slot, id) != NULL;
    spisor_memory_release(id);
    return noted;
}

/** Has the front door asked for tier by its own name, and shown what stands first in it; 0 when memory runs out. */
static int hand_tier(const map_reading *reading, const claude_tier *tier, const cJSON *primary, const char *name) {
    return cJSON_AddStringToObject(reading->models, tier->model_variable, tier->name) != NULL &&
           cJSON_AddStringToObject(reading->models, tier->name_variable, name) != NULL &&
           note_primary(reading, tier->name, primary);
}

static int hand_default(const map_reading *reading, const cJSON *primary) {
    return cJSON_AddStringToObject(reading->models, CLAUDE_MODEL_VARIABLE, DEFAULT_SLOT) != NULL &&
           note_primary(reading, DEFAULT_SLOT, primary);
}

/** Hands the slot of tier, NULL for the default one, whose first entry is primary, or warns; 0 when memory runs out. */
static int hand_primary(const map_reading *reading, const claude_tier *tier, const cJSON *primary) {
    const char *model = json_text(primary, "model");
    const char *stored_name = json_text(primary, "name");
    const char *name = stored_name != NULL && stored_name[0] != '\0' ? stored_name : model;
    if (!is_sendable_text(model) || (tier != NULL && !is_sendable_text(name))) {
        return warn(reading, tier == NULL ? DEFAULT_SLOT : tier->name,
                    " holds a model or name with a control character or a space at either end, so it was skipped");
    }
    return tier == NULL ? hand_default(reading, primary) : hand_tier(reading, tier, primary, name);
}

/** Adds the models of chain that can be sent to ids, each once; 0 when memory runs out. */
static int note_models(cJSON *ids, const cJSON *chain) {
    const cJSON *entry;
    cJSON_ArrayForEach(entry, chain) {
        if (!is_model(entry)) {
            continue;
        }
        char *id = full_id(entry);
        int noted = id != NULL && (holds_text(ids, id) || add_text_to(ids, id));
        spisor_memory_release(id);
        if (!noted) {
            return 0;
        }
    }
    return 1;
}

/** Notes slot, whose chain holds the user's own login, with the models beside it; 0 when memory runs out. */
static int note_own_login(const map_reading *reading, const char *slot, const cJSON *chain) {
    cJSON *beside = cJSON_AddArrayToObject(reading->mapped->own_login, slot);
    return beside != NULL && note_models(beside, chain);
}

/** Counts what the chain of the slot called name holds; 0 when memory runs out. */
static int note_chain(const map_reading *reading, const char *name, const cJSON *chain) {
    return note_models(reading->mapped->chosen, chain) &&
           (!forebay_model_map_holds_own_login(chain) || note_own_login(reading, name, chain));
}

static int hand_chain(const map_reading *reading, const claude_tier *tier, const cJSON *chain) {
    const cJSON *primary = forebay_model_map_primary(chain);
    return primary == NULL || forebay_model_map_holds_own_login(chain) || hand_primary(reading, tier, primary);
}

static int warn_of_no_tier(const map_reading *reading, const cJSON *chain) {
    return forebay_model_map_primary(chain) == NULL ||
           warn(reading, chain->string, " is none " CLAUDE_LABEL " has, and the front door still uses it");
}

/** Hands one slot of the map, or warns why it was skipped; 0 when memory runs out. */
static int hand_slot(const map_reading *reading, const cJSON *chain) {
    const claude_tier *tier = tier_of(chain->string);
    int is_handed = tier != NULL || is_default_slot(chain);
    const char *name = tier != NULL ? tier->name : is_handed ? DEFAULT_SLOT : chain->string;
    if (cJSON_GetObjectItem(reading->seen, name) != NULL) {
        return warn(reading, chain->string, " is there twice in two cases, so this one was skipped");
    }
    if (!forebay_model_map_is_chain(chain)) {
        return warn(reading, chain->string, " holds no list of {provider, model, name}, so it was skipped");
    }
    return cJSON_AddTrueToObject(reading->seen, name) != NULL && note_chain(reading, name, chain) &&
           (is_handed ? hand_chain(reading, tier, chain) : warn_of_no_tier(reading, chain));
}

/** Hands the slots of map that are the default one, or all the others; 0 when memory runs out. */
static int hand_slots(const map_reading *reading, const cJSON *map, int are_default) {
    const cJSON *chain;
    cJSON_ArrayForEach(chain, map) {
        if (is_default_slot(chain) == are_default && !hand_slot(reading, chain)) {
            return 0;
        }
    }
    return 1;
}

/** Hands every slot of the stored map, the default last; 0 when memory runs out. */
static int hand_map(const map_reading *reading, const cJSON *map) {
    if (map == NULL) {
        return 1;
    }
    if (!cJSON_IsObject(map)) {
        return warn(reading, NULL, " holds no object of tiers to lists of models, so no models were handed");
    }
    return hand_slots(reading, map, 0) && hand_slots(reading, map, 1);
}

int mapped_models_init(mapped_models *mapped) {
    *mapped = (mapped_models){cJSON_CreateArray(), cJSON_CreateArray(), cJSON_CreateObject(), cJSON_CreateObject()};
    return mapped->chosen != NULL && mapped->ids != NULL && mapped->primaries != NULL && mapped->own_login != NULL;
}

void mapped_models_end(mapped_models *mapped) {
    cJSON_Delete(mapped->chosen);
    cJSON_Delete(mapped->ids);
    cJSON_Delete(mapped->primaries);
    cJSON_Delete(mapped->own_login);
}

/** What the model of a full id is listed by, a part of that id. */
static const char *listed_id(const model_sizes *sizes, const char *id) {
    const char *own = strchr(id, ':') + 1;
    int is_by_full = listed_model(sizes->listing, id) != NULL ||
                     (listed_model(sizes->listing, own) == NULL && member(sizes->known, id) != NULL);
    return is_by_full ? id : own;
}

static cJSON *named_as_listed(const cJSON *full_ids, const model_sizes *sizes) {
    cJSON *ids = cJSON_CreateArray();
    const cJSON *full;
    cJSON_ArrayForEach(full, full_ids) {
        const char *id = listed_id(sizes, full->valuestring);
        if (ids == NULL || (!holds_text(ids, id) && !add_text_to(ids, id))) {
            cJSON_Delete(ids);
            return NULL;
        }
    }
    return ids;
}

int name_chosen_as_listed(mapped_models *mapped, const model_sizes *sizes) {
    cJSON *ids = named_as_listed(mapped->chosen, sizes);
    if (ids == NULL) {
        return 0;
    }
    cJSON_Delete(mapped->ids);
    mapped->ids = ids;
    return 1;
}

/** Has every slot of *slots, each a full id or a list of them, name its models as listed; 0 when memory runs out. */
static int name_slots(cJSON **slots, const model_sizes *sizes) {
    cJSON *named = cJSON_CreateObject();
    int is_whole = named != NULL;
    const cJSON *slot;
    cJSON_ArrayForEach(slot, *slots) {
        cJSON *ids = cJSON_IsArray(slot) ? named_as_listed(slot, sizes) : cJSON_CreateString(listed_id(sizes, slot->valuestring));
        if (!is_whole || ids == NULL || !cJSON_AddItemToObject(named, slot->string, ids)) {
            cJSON_Delete(ids);
            is_whole = 0;
        }
    }
    if (!is_whole) {
        cJSON_Delete(named);
        return 0;
    }
    cJSON_Delete(*slots);
    *slots = named;
    return 1;
}

int name_mapped_as_listed(mapped_models *mapped, const model_sizes *sizes) {
    return name_chosen_as_listed(mapped, sizes) && name_slots(&mapped->primaries, sizes) && name_slots(&mapped->own_login, sizes);
}

const char *fallback_slot(const mapped_models *mapped) {
    if (member(mapped->primaries, DEFAULT_SLOT) != NULL) {
        return DEFAULT_SLOT;
    }
    for (size_t index = 0; index < CLAUDE_TIER_COUNT; index++) {
        if (member(mapped->primaries, CLAUDE_TIERS[index].name) != NULL) {
            return CLAUDE_TIERS[index].name;
        }
    }
    return NULL;
}

const char *fallback_model(const mapped_models *mapped) {
    const char *slot = fallback_slot(mapped);
    return slot == NULL ? cJSON_GetStringValue(mapped->ids->child) : json_text(mapped->primaries, slot);
}

int hand_models(const cJSON *map, cJSON *models, mapped_models *mapped, cJSON *warnings) {
    map_reading reading = {models, mapped, cJSON_CreateObject(), warnings};
    int handed = reading.seen != NULL && hand_map(&reading, map);
    cJSON_Delete(reading.seen);
    return handed;
}
