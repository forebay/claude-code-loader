#include "model_answers.h"

#include <stdio.h>
#include <string.h>

#include "claude.h"
#include "loader_id.h"
#include "model_map/model_map.h"
#include "program/service_refusal.h"
#include "spisor/allocation.h"
#include "spisor/json_value.h"
#include "text.h"

#define UNCHOSEN_SLOT "$routing.unchosen"
#define AUTHORIZATION "authorization"
#define PLACEHOLDER "Bearer placeholder"
#define SOME_LOGIN "Bearer login"
#define LONGEST_MODEL_NAME 32

/** What the service is asked with; every text is borrowed from the question or from `offered`. */
typedef struct flow_facts {
    /** The question's providers, one that has not said offering what the user chose of it. */
    cJSON *offered;
    const char **tier_order;
    const char **tier_fallback;
    forebay_routing_profile profile;
    forebay_catalog_model *models;
    forebay_catalog_provider *catalog;
    const char **names;
    forebay_planned_provider *planned;
    size_t provider_count;
} flow_facts;

static void *allocate_some(int count, size_t size) {
    return spisor_memory_allocate_zeroed((size_t)count + 1, size);
}

/** The texts of list, freed as one block; NULL when memory runs out. */
static const char **texts_of(const cJSON *list, size_t *count) {
    const char **texts = allocate_some(cJSON_GetArraySize(list), sizeof *texts);
    const cJSON *text;
    *count = 0;
    cJSON_ArrayForEach(text, list) {
        if (texts != NULL && cJSON_IsString(text)) {
            texts[(*count)++] = text->valuestring;
        }
    }
    return texts;
}

static uint64_t whole_number(const cJSON *routing, const char *name) {
    const cJSON *number = member(routing, name);
    return cJSON_IsNumber(number) && number->valuedouble > 0 ? (uint64_t)number->valuedouble : 0;
}

static int read_profile(const cJSON *routing, flow_facts *facts) {
    forebay_routing_profile *profile = &facts->profile;
    const char *source = json_text(routing, "tierSourceProvider");
    *profile = (forebay_routing_profile){.size = sizeof *profile,
                                         .tier_source_provider = source == NULL ? "" : source,
                                         .tier_regex = json_text(routing, "tierRegex"),
                                         .native_model_pattern = json_text(routing, "nativeModelPattern"),
                                         .default_context = whole_number(routing, "defaultContext"),
                                         .default_output = whole_number(routing, "defaultOutput")};
    facts->tier_order = texts_of(member(routing, "tierOrder"), &profile->tier_order_count);
    facts->tier_fallback = texts_of(member(routing, "tierFallback"), &profile->tier_fallback_count);
    profile->tier_order = facts->tier_order;
    profile->tier_fallback = facts->tier_fallback;
    return facts->tier_order != NULL && facts->tier_fallback != NULL;
}

static int add_chosen_model(cJSON *models, const cJSON *entry, const char *provider) {
    const char *chosen = json_text(entry, "provider");
    const char *id = json_text(entry, "model");
    if (chosen == NULL || id == NULL || strcmp(chosen, provider) != 0) {
        return 1;
    }
    cJSON *model = cJSON_CreateObject();
    if (model != NULL && cJSON_AddStringToObject(model, "id", id) != NULL && cJSON_AddItemToArray(models, model)) {
        return 1;
    }
    cJSON_Delete(model);
    return 0;
}

/** The models the user chose of provider, freed; NULL when memory runs out. */
static cJSON *chosen_models(const cJSON *map, const char *provider) {
    cJSON *models = cJSON_CreateArray();
    int is_whole = models != NULL;
    const cJSON *chain;
    const cJSON *entry;
    cJSON_ArrayForEach(chain, map) {
        cJSON_ArrayForEach(entry, chain) {
            is_whole = is_whole && add_chosen_model(models, entry, provider);
        }
    }
    if (!is_whole) {
        cJSON_Delete(models);
        return NULL;
    }
    return models;
}

static int offer_chosen(cJSON *provider, const cJSON *map) {
    cJSON *models = chosen_models(map, json_text(provider, "name"));
    if (models != NULL && cJSON_ReplaceItemInObjectCaseSensitive(provider, "models", models)) {
        return 1;
    }
    cJSON_Delete(models);
    return 0;
}

static cJSON *offered_by(const cJSON *providers, const cJSON *map) {
    cJSON *offered = cJSON_Duplicate(providers, 1);
    int is_whole = offered != NULL;
    cJSON *provider;
    cJSON_ArrayForEach(provider, offered) {
        is_whole = is_whole && (!cJSON_IsNull(member(provider, "models")) || offer_chosen(provider, map));
    }
    if (!is_whole) {
        cJSON_Delete(offered);
        return NULL;
    }
    return offered;
}

static int count_models(const cJSON *providers) {
    int count = 0;
    const cJSON *provider;
    cJSON_ArrayForEach(provider, providers) {
        count += cJSON_GetArraySize(member(provider, "models"));
    }
    return count;
}

static void fill_provider(flow_facts *facts, const cJSON *provider, forebay_catalog_model *models) {
    size_t index = facts->provider_count++;
    forebay_catalog_provider *offered = &facts->catalog[index];
    const cJSON *model;
    *offered = (forebay_catalog_provider){.provider = json_text(provider, "name"), .models = models};
    facts->names[index] = offered->provider;
    facts->planned[index] = (forebay_planned_provider){.id = offered->provider, .is_serving = 1, .reason = ""};
    cJSON_ArrayForEach(model, member(provider, "models")) {
        models[offered->model_count].id = json_text(model, "id");
        models[offered->model_count++].name = json_text(model, "name");
    }
}

static int read_providers(const model_question *question, flow_facts *facts) {
    int count = cJSON_GetArraySize(question->providers);
    size_t filled = 0;
    const cJSON *provider;
    facts->offered = offered_by(question->providers, member(question->routing, "modelMap"));
    facts->models = allocate_some(count_models(facts->offered), sizeof *facts->models);
    facts->catalog = allocate_some(count, sizeof *facts->catalog);
    facts->names = allocate_some(count, sizeof *facts->names);
    facts->planned = allocate_some(count, sizeof *facts->planned);
    if (facts->offered == NULL || facts->models == NULL || facts->catalog == NULL || facts->names == NULL ||
        facts->planned == NULL) {
        return 0;
    }
    cJSON_ArrayForEach(provider, facts->offered) {
        fill_provider(facts, provider, facts->models + filled);
        filled += facts->catalog[facts->provider_count - 1].model_count;
    }
    return 1;
}

static void release_facts(flow_facts *facts) {
    spisor_memory_release((void *)facts->tier_order);
    spisor_memory_release((void *)facts->tier_fallback);
    spisor_memory_release(facts->models);
    spisor_memory_release(facts->catalog);
    spisor_memory_release((void *)facts->names);
    spisor_memory_release(facts->planned);
    cJSON_Delete(facts->offered);
}

static int is_anything_in(const forebay_model_map_answer *mapped) {
    for (size_t index = 0; index < mapped->slot_count; index++) {
        if (mapped->slots[index].count > 0) {
            return 1;
        }
    }
    return 0;
}

/**
 * The settings the map is asked for by, which borrow routing; NULL when memory runs out.
 *
 * @implNote cJSON_AddItemReferenceToObject loses its reference when memory runs out for the name.
 */
static cJSON *settings_with(const cJSON *routing) {
    cJSON *settings = cJSON_CreateObject();
    cJSON *borrowed = cJSON_CreateObjectReference(routing->child);
    if (borrowed != NULL && cJSON_AddItemToObject(settings, "routing", borrowed)) {
        return settings;
    }
    cJSON_Delete(borrowed);
    cJSON_Delete(settings);
    return NULL;
}

/** Asks for the slots of the map, released by the caller whatever comes back. */
static spisor_status ask_map(const model_question *question, const flow_facts *facts, forebay_model_map_answer *mapped,
                             spisor_refusal *refusal) {
    spisor_value_tree settings = SPISOR_INIT(spisor_value_tree);
    cJSON *record = settings_with(question->routing);
    spisor_status status = record == NULL ? SPISOR_OUT_OF_MEMORY : spisor_value_of_json(record, &settings);
    if (status == SPISOR_OK) {
        forebay_model_map_argument argument = {.size = sizeof argument,
                                               .profile = &facts->profile,
                                               .settings = &settings.root,
                                               .providers = facts->catalog,
                                               .provider_count = facts->provider_count};
        status = question->flow->model_map(question->flow->context, &argument, mapped, refusal);
    }
    spisor_value_release(&settings);
    cJSON_Delete(record);
    return status;
}

/** The slots of mapped and the one that tells the service that nothing is chosen, or why nobody knows; NULL without memory. */
static forebay_slot *told_slots(const forebay_model_map_answer *mapped, const forebay_assignment *doubt, size_t *count) {
    forebay_slot *slots = allocate_some((int)mapped->slot_count, sizeof *slots);
    *count = mapped->slot_count;
    if (slots == NULL) {
        return NULL;
    }
    memcpy(slots, mapped->slots, mapped->slot_count * sizeof *slots);
    if (doubt->model != NULL) {
        slots[(*count)++] = (forebay_slot){UNCHOSEN_SLOT, doubt, 1};
    } else if (!is_anything_in(mapped)) {
        slots[(*count)++] = (forebay_slot){UNCHOSEN_SLOT, NULL, 0};
    }
    return slots;
}

static const char *answerer_of(const forebay_step_answer *step, int has_own_login) {
    int is_login = step->kind == FOREBAY_STEP_PASS_THROUGH || step->kind == FOREBAY_STEP_CALL_OWN_SERVICE;
    return step->kind == FOREBAY_STEP_CALL_PROVIDER ? "model" : is_login && has_own_login ? "login" : "nobody";
}

static int add_answer(cJSON *answers, const forebay_step_answer *step, int has_own_login) {
    int is_model = step->kind == FOREBAY_STEP_CALL_PROVIDER;
    cJSON *answer = cJSON_CreateObject();
    if (answer != NULL && cJSON_AddStringToObject(answer, "answeredBy", answerer_of(step, has_own_login)) != NULL &&
        add_optional_text(answer, "provider", is_model ? step->provider : NULL) &&
        add_optional_text(answer, "model", is_model ? step->model : NULL) && cJSON_AddItemToArray(answers, answer)) {
        return 1;
    }
    cJSON_Delete(answer);
    return 0;
}

/**
 * Asks for the first step of a prompt for tier and adds who it goes to.
 *
 * @implNote Asked by one of Claude Code's own ids, as it asks for a tier the user's login may answer, which the service takes
 * for the tier's slot as it does the bare name.
 */
static spisor_status ask_tier(const model_question *question, const flow_facts *facts, const forebay_slot *slots,
                              size_t slot_count, const char *tier, cJSON *answers, spisor_refusal *refusal) {
    char model[LONGEST_MODEL_NAME];
    const forebay_pair login = {AUTHORIZATION, SOME_LOGIN};
    forebay_own_service own = {.size = sizeof own,
                               .headers = question->has_own_login ? &login : NULL,
                               .header_count = question->has_own_login ? 1 : 0,
                               .placeholder_authorization = PLACEHOLDER,
                               .has_body = 1,
                               .sign_in = "type /login"};
    forebay_session_plan plan = {.size = sizeof plan, .providers = facts->planned, .provider_count = facts->provider_count};
    forebay_step_argument argument = {.size = sizeof argument,
                                      .providers = facts->names,
                                      .provider_count = facts->provider_count,
                                      .profile = &facts->profile,
                                      .slots = slots,
                                      .slot_count = slot_count,
                                      .catalog = facts->catalog,
                                      .catalog_count = facts->provider_count,
                                      .model = model,
                                      .refreshed = 1,
                                      .interface_command = LOADER_COMMAND,
                                      .operation = FOREBAY_OPERATION_MESSAGE,
                                      .session = &plan,
                                      .own_service = &own};
    forebay_step_answer step = SPISOR_INIT(forebay_step_answer);
    snprintf(model, sizeof model, CLAUDE_OWN_MODELS "%s", tier);
    spisor_status status = question->flow->step(question->flow->context, &argument, &step, refusal);
    if (status == SPISOR_OK && !add_answer(answers, &step, question->has_own_login)) {
        status = SPISOR_OUT_OF_MEMORY;
    }
    question->flow->release_walk(question->flow->context, step.walk);
    question->flow->release_step_answer(question->flow->context, &step);
    return status;
}

static spisor_status ask_tiers(const model_question *question, const flow_facts *facts,
                               const forebay_model_map_answer *mapped, cJSON *answers, spisor_refusal *refusal) {
    const forebay_assignment doubt = {.provider = "", .model = question->doubt};
    size_t slot_count;
    forebay_slot *slots = told_slots(mapped, &doubt, &slot_count);
    spisor_status status = slots == NULL ? SPISOR_OUT_OF_MEMORY : SPISOR_OK;
    for (size_t index = 0; status == SPISOR_OK && index < CLAUDE_TIER_COUNT; index++) {
        status = ask_tier(question, facts, slots, slot_count, CLAUDE_TIERS[index].name, answers, refusal);
    }
    spisor_memory_release(slots);
    return status;
}

cJSON *model_answers(const model_question *question, cJSON **refusal) {
    const forebay_routing_definition *flow = question->flow;
    flow_facts facts = {0};
    forebay_model_map_answer mapped = SPISOR_INIT(forebay_model_map_answer);
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    cJSON *answers = cJSON_CreateArray();
    int is_ready = answers != NULL && read_profile(question->routing, &facts) && read_providers(question, &facts);
    spisor_status status = is_ready ? ask_map(question, &facts, &mapped, &why) : SPISOR_OUT_OF_MEMORY;
    if (status == SPISOR_OK) {
        status = ask_tiers(question, &facts, &mapped, answers, &why);
    }
    *refusal = status == SPISOR_OK ? NULL : spisor_program_service_refusal(LOADER_COMMAND, status, &why);
    flow->release_refusal(flow->context, &why);
    flow->release_model_map_answer(flow->context, &mapped);
    release_facts(&facts);
    if (status != SPISOR_OK) {
        cJSON_Delete(answers);
        return NULL;
    }
    return answers;
}
