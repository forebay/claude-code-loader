#include "model_choices.h"

#include <string.h>

#include "claude.h"
#include "front_door.h"
#include "loader_id.h"
#include "model_answers.h"
#include "model_map/model_map.h"
#include "program/service_refusal.h"
#include "spisor/json_value.h"
#include "text.h"

#define ROUTING_SETTING "routing"
#define MAP_MEMBER "modelMap"
#define OWN_LOGIN_MEMBER "ownLogin"

/** What the front door's settings hold: `routing` with the map in it, and why it cannot be told what the user chose. */
typedef struct stored_choices {
    cJSON *routing;
    cJSON *doubt;
} stored_choices;

static void release_stored(stored_choices *stored) {
    cJSON_Delete(stored->routing);
    cJSON_Delete(stored->doubt);
}

static spisor_status read_routing(const model_place *place, cJSON **routing, spisor_refusal *why) {
    const runtime_config_definition *config = place->config;
    runtime_config_get_argument argument = {sizeof argument, ROUTING_SETTING};
    spisor_value_tree held = SPISOR_INIT(spisor_value_tree);
    spisor_status status = config->get(config->context, place->front_door, &argument, &held, why);
    if (status == SPISOR_OK) {
        status = spisor_json_of_value(&held.root, routing);
    } else if (status == SPISOR_NONE) {
        *routing = cJSON_CreateObject();
        status = *routing == NULL ? SPISOR_OUT_OF_MEMORY : SPISOR_OK;
    }
    config->release_tree(config->context, &held);
    return status;
}

/** @implNote The note of a setting that names no address says only that it is lost or that nobody can know. */
static spisor_status read_doubt(const model_place *place, cJSON **doubt, spisor_refusal *why) {
    const runtime_config_definition *config = place->config;
    runtime_config_get_argument argument = {sizeof argument, FRONT_DOOR_MODEL_MAP_SETTING};
    runtime_config_note_answer note = SPISOR_INIT(runtime_config_note_answer);
    spisor_status status = config->note(config->context, place->front_door, &argument, &note, why);
    if (status == SPISOR_OK || status == SPISOR_NONE) {
        *doubt = status == SPISOR_OK && note.note != NULL ? cJSON_CreateString(note.note) : cJSON_CreateNull();
        status = *doubt == NULL ? SPISOR_OUT_OF_MEMORY : SPISOR_OK;
    }
    config->release_note_answer(config->context, &note);
    return status;
}

/** Reads what is stored now, released by the caller whatever comes back; 0 as model_choices. */
static int read_stored(const model_place *place, stored_choices *stored, cJSON **refusal) {
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    spisor_status status = read_routing(place, &stored->routing, &why);
    if (status == SPISOR_OK) {
        status = read_doubt(place, &stored->doubt, &why);
    }
    *refusal = status == SPISOR_OK ? NULL : spisor_program_service_refusal(LOADER_COMMAND, status, &why);
    place->config->release_refusal(place->config->context, &why);
    return status == SPISOR_OK;
}

/** The chain of slot, whose name counts in any case as the front door reads it; NULL for none. */
static cJSON *chain_of(const cJSON *map, const char *slot) {
    return cJSON_IsObject(map) ? cJSON_GetObjectItem(map, slot) : NULL;
}

static const cJSON *provider_named(const cJSON *providers, const char *name) {
    const cJSON *provider;
    cJSON_ArrayForEach(provider, providers) {
        const char *its = json_text(provider, "name");
        if (its != NULL && name != NULL && strcmp(its, name) == 0) {
            return provider;
        }
    }
    return NULL;
}

/** What providers list as model of provider; NULL when they do not. */
static const cJSON *listed_model(const cJSON *providers, const char *provider, const char *model) {
    const cJSON *listed;
    cJSON_ArrayForEach(listed, member(provider_named(providers, provider), "models")) {
        const char *id = json_text(listed, "id");
        if (id != NULL && model != NULL && strcmp(id, model) == 0) {
            return listed;
        }
    }
    return NULL;
}

static const char *standing_of(const cJSON *providers, const char *provider, const char *model) {
    int is_silent = cJSON_IsNull(member(provider_named(providers, provider), "models"));
    return is_silent ? "unknown" : listed_model(providers, provider, model) != NULL ? "there" : "gone";
}

/** What the user knows a model as: the name its provider lists, else the one stored with the choice, else its id. */
static const char *name_of(const cJSON *providers, const cJSON *chosen, const char *provider, const char *model) {
    const char *listed = filled_text(json_text(listed_model(providers, provider, model), "name"));
    const char *stored = filled_text(json_text(chosen, "name"));
    return listed != NULL ? listed : stored != NULL ? stored : model;
}

static int add_entry(cJSON *chain, const cJSON *providers, const cJSON *chosen) {
    int is_login = forebay_model_map_is_own_login(chosen);
    const char *provider = is_login ? NULL : json_text(chosen, "provider");
    const char *model = is_login ? NULL : json_text(chosen, "model");
    cJSON *entry = cJSON_CreateObject();
    if (entry != NULL && cJSON_AddBoolToObject(entry, "isOwnLogin", is_login) != NULL &&
        add_optional_text(entry, "provider", provider) && add_optional_text(entry, "model", model) &&
        add_optional_text(entry, "name", is_login ? NULL : name_of(providers, chosen, provider, model)) &&
        cJSON_AddStringToObject(entry, "standing", is_login ? "there" : standing_of(providers, provider, model)) != NULL &&
        cJSON_AddItemToArray(chain, entry)) {
        return 1;
    }
    cJSON_Delete(entry);
    return 0;
}

static int add_chain(cJSON *slot, const cJSON *providers, const cJSON *stored) {
    cJSON *chain = cJSON_AddArrayToObject(slot, "chain");
    int is_whole = chain != NULL;
    const cJSON *chosen;
    cJSON_ArrayForEach(chosen, stored) {
        is_whole = is_whole && add_entry(chain, providers, chosen);
    }
    return is_whole;
}

/** The entry of any slot that names model of provider, so that a name stored with it is known; NULL for none. */
static const cJSON *chosen_anywhere(const cJSON *map, const char *provider, const char *model) {
    const cJSON *chain;
    const cJSON *entry;
    cJSON_ArrayForEach(chain, map) {
        cJSON_ArrayForEach(entry, chain) {
            const char *its_provider = json_text(entry, "provider");
            const char *its_model = json_text(entry, "model");
            if (its_provider != NULL && its_model != NULL && strcmp(its_provider, provider) == 0 &&
                strcmp(its_model, model) == 0) {
                return entry;
            }
        }
    }
    return NULL;
}

static int add_answer(cJSON *slot, const cJSON *providers, const cJSON *map, const cJSON *answer) {
    const char *provider = json_text(answer, "provider");
    const char *model = json_text(answer, "model");
    const char *name =
        model == NULL ? NULL : name_of(providers, chosen_anywhere(map, provider, model), provider, model);
    return cJSON_AddStringToObject(slot, "answeredBy", json_text(answer, "answeredBy")) != NULL &&
           add_optional_text(slot, "provider", provider) && add_optional_text(slot, "model", model) &&
           add_optional_text(slot, "answer", name);
}

static int add_slot(cJSON *slots, const model_place *place, const cJSON *map, const char *name, const cJSON *answer) {
    const cJSON *chosen = chain_of(map, name);
    cJSON *stored = cJSON_IsArray(chosen) ? cJSON_Duplicate(chosen, 1) : cJSON_CreateArray();
    cJSON *slot = cJSON_CreateObject();
    int is_kept = slot != NULL && stored != NULL && cJSON_AddItemToObject(slot, "stored", stored);
    if (!is_kept) {
        cJSON_Delete(stored);
    }
    if (is_kept && cJSON_AddStringToObject(slot, "name", name) != NULL && add_chain(slot, place->providers, stored) &&
        add_answer(slot, place->providers, map, answer) && cJSON_AddItemToArray(slots, slot)) {
        return 1;
    }
    cJSON_Delete(slot);
    return 0;
}

static int add_slots(cJSON *choices, const model_place *place, const cJSON *map, const cJSON *answers) {
    cJSON *slots = cJSON_AddArrayToObject(choices, "slots");
    int is_whole = slots != NULL;
    for (int index = 0; is_whole && index < CLAUDE_TIER_COUNT; index++) {
        is_whole = add_slot(slots, place, map, CLAUDE_TIERS[index].name, cJSON_GetArrayItem(answers, index));
    }
    return is_whole;
}

static int is_any_chosen(const cJSON *map) {
    const cJSON *chain;
    cJSON_ArrayForEach(chain, map) {
        if (cJSON_GetArraySize(chain) > 0) {
            return 1;
        }
    }
    return 0;
}

/** The choices that stored makes; NULL as model_choices. */
static cJSON *choices_from(const model_place *place, const stored_choices *stored, cJSON **refusal) {
    const cJSON *map = member(stored->routing, MAP_MEMBER);
    model_question question = {place->flow, stored->routing, place->providers, place->has_own_login,
                               cJSON_GetStringValue(stored->doubt)};
    cJSON *answers = model_answers(&question, refusal);
    cJSON *choices = answers == NULL ? NULL : cJSON_CreateObject();
    int is_whole = choices != NULL && add_slots(choices, place, map, answers) &&
                   cJSON_AddBoolToObject(choices, "isAnyChosen", is_any_chosen(map)) != NULL &&
                   add_optional_text(choices, "doubt", question.doubt);
    cJSON_Delete(answers);
    if (!is_whole) {
        cJSON_Delete(choices);
        return NULL;
    }
    return choices;
}

cJSON *model_choices(const model_place *place, cJSON **refusal) {
    stored_choices stored = {0};
    cJSON *choices = read_stored(place, &stored, refusal) ? choices_from(place, &stored, refusal) : NULL;
    release_stored(&stored);
    return choices;
}

cJSON *model_own_login(void) {
    cJSON *entry = cJSON_CreateObject();
    if (entry != NULL && cJSON_AddTrueToObject(entry, OWN_LOGIN_MEMBER) == NULL) {
        cJSON_Delete(entry);
        return NULL;
    }
    return entry;
}

static int is_same_text(const cJSON *one, const cJSON *other, const char *name) {
    const char *text = json_text(one, name);
    const char *others = json_text(other, name);
    return text != NULL && others != NULL && strcmp(text, others) == 0;
}

/** Whether both are answered by the same model, whatever name each was stored with. */
static int is_same_target(const cJSON *one, const cJSON *other) {
    int is_login = forebay_model_map_is_own_login(one);
    return is_login == forebay_model_map_is_own_login(other) &&
           (is_login || (is_same_text(one, other, "provider") && is_same_text(one, other, "model")));
}

static int add_copy(cJSON *chain, const cJSON *entry) {
    cJSON *copy = cJSON_Duplicate(entry, 1);
    if (copy != NULL && cJSON_AddItemToArray(chain, copy)) {
        return 1;
    }
    cJSON_Delete(copy);
    return 0;
}

/** The chain change makes of the one the page saw, freed by the caller; NULL when memory runs out. */
static cJSON *changed_chain(const model_change *change) {
    cJSON *chain = cJSON_CreateArray();
    int is_whole = chain != NULL;
    size_t index = 0;
    const cJSON *entry;
    cJSON_ArrayForEach(entry, change->seen) {
        int is_replaced = index++ == change->at;
        const cJSON *kept = is_replaced ? change->entry : entry;
        int is_moved = !is_replaced && change->entry != NULL && is_same_target(entry, change->entry);
        is_whole = is_whole && (kept == NULL || is_moved || add_copy(chain, kept));
    }
    if (is_whole && change->entry != NULL && change->at >= index) {
        is_whole = add_copy(chain, change->entry);
    }
    if (!is_whole) {
        cJSON_Delete(chain);
        return NULL;
    }
    return chain;
}

/** Puts chain, which is taken over, into map for slot, an empty one taking the slot out; 0 when memory runs out. */
static int put_chain(cJSON *map, const char *slot, cJSON *chain) {
    const cJSON *held = chain_of(map, slot);
    int is_put;
    if (chain != NULL && chain->child == NULL) {
        cJSON_DeleteItemFromObject(map, slot);
        cJSON_Delete(chain);
        return 1;
    }
    is_put = chain != NULL && (held == NULL ? cJSON_AddItemToObject(map, slot, chain)
                                            : cJSON_ReplaceItemInObjectCaseSensitive(map, held->string, chain));
    if (!is_put) {
        cJSON_Delete(chain);
    }
    return is_put;
}

/** The map of routing, an empty one put there when it has none; NULL when memory runs out. */
static cJSON *map_in(cJSON *routing) {
    cJSON *map = cJSON_GetObjectItemCaseSensitive(routing, MAP_MEMBER);
    if (cJSON_IsObject(map)) {
        return map;
    }
    cJSON_DeleteItemFromObjectCaseSensitive(routing, MAP_MEMBER);
    return cJSON_AddObjectToObject(routing, MAP_MEMBER);
}

static int apply(cJSON *routing, const model_change *change) {
    cJSON *map = map_in(routing);
    return map != NULL && put_chain(map, change->slot, changed_chain(change));
}

cJSON *model_choices_after(const model_place *place, const model_change *change, cJSON **refusal) {
    stored_choices stored = {0};
    cJSON *choices = NULL;
    if (read_stored(place, &stored, refusal) && apply(stored.routing, change)) {
        choices = choices_from(place, &stored, refusal);
    }
    release_stored(&stored);
    return choices;
}

/** @implNote A doubt the page did not show says that other choices it does show are lost, and a write would settle that. */
static int is_doubt_seen(const cJSON *doubt, const model_change *change) {
    const char *text = cJSON_GetStringValue(doubt);
    return text == NULL || (change->doubt != NULL && strcmp(text, change->doubt) == 0);
}

/** Whether the slot holds in stored what the page showed of it. */
static int is_as_seen(const stored_choices *stored, const model_change *change) {
    const cJSON *chain = chain_of(member(stored->routing, MAP_MEMBER), change->slot);
    if (!is_doubt_seen(stored->doubt, change)) {
        return 0;
    }
    return cJSON_GetArraySize(chain) == 0 ? cJSON_GetArraySize(change->seen) == 0 : cJSON_Compare(chain, change->seen, 1);
}

static spisor_status write_map(const model_place *place, const cJSON *map, spisor_refusal *why) {
    const runtime_config_definition *config = place->config;
    spisor_value_tree value = SPISOR_INIT(spisor_value_tree);
    runtime_config_set_answer answer = SPISOR_INIT(runtime_config_set_answer);
    spisor_status status = spisor_value_of_json(map, &value);
    if (status == SPISOR_OK) {
        runtime_settings_change change = {.size = sizeof change, .key = FRONT_DOOR_MODEL_MAP_SETTING, .value = &value.root,
                                          .layer = RUNTIME_SETTINGS_LAYER_DEFAULT};
        status = config->set(config->context, place->front_door, &change, &answer, why);
    }
    config->release_set_answer(config->context, &answer);
    spisor_value_release(&value);
    return status;
}

/** Writes change over what is stored; 0 with *refusal set, or with it NULL when memory runs out. */
static int write_change(const model_place *place, cJSON *routing, const model_change *change, cJSON **refusal) {
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    spisor_status status = apply(routing, change) ? write_map(place, member(routing, MAP_MEMBER), &why) : SPISOR_OUT_OF_MEMORY;
    *refusal = status == SPISOR_OK ? NULL : spisor_program_service_refusal(LOADER_COMMAND, status, &why);
    place->config->release_refusal(place->config->context, &why);
    return status == SPISOR_OK;
}

/** {isChanged, choices} with the choices as they are now; NULL as model_choices. */
static cJSON *change_answer(const model_place *place, int is_changed, cJSON **refusal) {
    cJSON *choices = model_choices(place, refusal);
    cJSON *answer = choices == NULL ? NULL : cJSON_CreateObject();
    if (answer != NULL && cJSON_AddBoolToObject(answer, "isChanged", is_changed) != NULL &&
        cJSON_AddItemToObject(answer, "choices", choices)) {
        return answer;
    }
    cJSON_Delete(choices);
    cJSON_Delete(answer);
    return NULL;
}

cJSON *change_models(const model_place *place, const model_change *change, cJSON **refusal) {
    stored_choices stored = {0};
    int is_read = read_stored(place, &stored, refusal);
    int is_seen = is_read && is_as_seen(&stored, change);
    int may_answer = is_read && (!is_seen || write_change(place, stored.routing, change, refusal));
    release_stored(&stored);
    return may_answer ? change_answer(place, is_seen, refusal) : NULL;
}
