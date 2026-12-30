#include "environment/tiers.h"

#include <string.h>

#include "claude.h"
#include "environment/full_id.h"
#include "environment/listing.h"
#include "environment/variables.h"
#include "program/environment.h"
#include "spisor/allocation.h"
#include "text.h"

#define ANSWER_DEADLINE_MILLISECONDS 3000

/** What a tier left out is asked and weighed with. */
typedef struct tier_question {
    const char *address;
    const model_sizes *sizes;
    session_models *models;
} tier_question;

static int is_own(const char *model) {
    return strncmp(model, CLAUDE_OWN_MODELS, strlen(CLAUDE_OWN_MODELS)) == 0;
}

/** The longest reply a request of the session may ask for: the limit set for it, else the smallest a mapped model states. */
static double reply_limit(const cJSON *environment, const tier_question *question) {
    double limit = token_count(environment, CLAUDE_REPLY_VARIABLE);
    const cJSON *id;
    if (limit > 0) {
        return limit;
    }
    cJSON_ArrayForEach(id, question->models->ids) {
        double output = told_size(question->sizes, id->valuestring).output;
        limit = output > 0 && (limit == 0 || output < limit) ? output : limit;
    }
    return limit;
}

/** Whether a model the user did not map is known to take every request the session's limits allow. */
static int reaches_limits(const cJSON *environment, const tier_question *question, const char *model) {
    smallest_model size = told_size(question->sizes, model);
    double window = token_count(environment, CLAUDE_WINDOW_VARIABLE);
    return window > 0 && size.window >= window &&
           (size.output == 0 || size.output >= reply_limit(environment, question));
}

/** The model to hand a tier that `answering` would answer: itself, or the fallback for one too small and not mapped. */
static const char *model_to_hand(const cJSON *environment, const tier_question *question, const char *answering) {
    const session_models *models = question->models;
    return models->fallback == NULL || holds_text(models->ids, answering) || reaches_limits(environment, question, answering)
               ? answering
               : models->fallback;
}

static int add_unless_set(cJSON *environment, const char *name, const char *value) {
    return spisor_program_variable(environment, name) != NULL ||
           cJSON_AddStringToObject(environment, name, value) != NULL;
}

/** Sets tier's variables unless they are set, to what it is asked by and what is shown; 0 when memory runs out. */
static int name_tier(cJSON *environment, const claude_tier *tier, const char *asked, const char *shown) {
    return add_unless_set(environment, tier->model_variable, asked) &&
           add_unless_set(environment, tier->name_variable, shown);
}

static int holds_own_login(const session_models *models) {
    return cJSON_GetArraySize(models->own_login) > 0;
}

/** Whether what answers tier may be the own login, by its own slot or by the default one. */
static int may_reach_own_login(const session_models *models, const char *tier) {
    return member(models->own_login, tier) != NULL || member(models->own_login, "default") != NULL;
}

static int is_left_open(const session_models *models) {
    return models->awaited != NULL && models->fallback == NULL && !holds_own_login(models);
}

static int note_answering(session_models *models, const char *model) {
    return holds_text(models->ids, model) || add_text_to(models->ids, model);
}

/** Leaves tier to the front door, what answers it now, NULL for nothing, counting all the same. */
static int leave_open(cJSON *environment, const tier_question *question, const claude_tier *tier, const char *answering) {
    question->models->is_open = 1;
    return name_tier(environment, tier, tier->name, tier->name) &&
           (answering == NULL || note_answering(question->models, answering));
}

/** What the front door is asked by for tier, which `answering` answers now, so that model does. */
static const char *asked_by(const session_models *models, const char *tier, const char *answering, const char *model) {
    int is_fallback = models->fallback != NULL && strcmp(model, models->fallback) == 0;
    if (strcmp(model, answering) == 0 && models->awaited == NULL) {
        return tier;
    }
    return is_fallback && models->fallback_slot != NULL ? models->fallback_slot : model;
}

/** Has model answer tier, which joins those that answer when the user mapped none; 0 when memory runs out. */
static int hand_tier(cJSON *environment, const tier_question *question, const claude_tier *tier, const char *answering) {
    session_models *models = question->models;
    const char *model = model_to_hand(environment, question, answering);
    models->are_settled = models->awaited != NULL;
    return name_tier(environment, tier, asked_by(models, tier->name, answering, model), shown_id(model)) &&
           (models->fallback != NULL || note_answering(models, model));
}

/** The full id of what the front door says answers, NULL for nothing or what cannot be handed on; 0 when memory runs out. */
static int read_answering(const cJSON *answer, char **full) {
    const char *provider = json_text(answer, "provider");
    const char *id = json_text(answer, "id");
    int is_told = provider != NULL && id != NULL && is_sendable_text(provider) && is_sendable_text(id);
    *full = is_told ? listed_full_id(provider, id) : NULL;
    return !is_told || *full != NULL;
}

static int add_answering_model(cJSON *environment, const tier_question *question, const claude_tier *tier) {
    cJSON *answer = question->address == NULL
                        ? NULL
                        : front_door_model(question->address, tier->name, ANSWER_DEADLINE_MILLISECONDS);
    const char *model = json_text(answer, "id");
    char *full = NULL;
    int added = read_answering(answer, &full);
    if (model != NULL && is_own(model)) {
        question->models->has_own = 1;
    } else if (is_left_open(question->models)) {
        added = added && leave_open(environment, question, tier, full);
    } else if (full != NULL) {
        added = hand_tier(environment, question, tier, full);
    }
    spisor_memory_release(full);
    cJSON_Delete(answer);
    return added;
}

int add_unmapped_tiers(cJSON *environment, const char *address, const model_sizes *sizes, session_models *models) {
    tier_question question = {address, sizes, models};
    models->has_own = models->has_own || holds_own_login(models);
    for (size_t index = 0; index < CLAUDE_TIER_COUNT; index++) {
        const claude_tier *tier = &CLAUDE_TIERS[index];
        int is_left_out = spisor_program_variable(environment, tier->model_variable) == NULL &&
                          !may_reach_own_login(models, tier->name);
        if (is_left_out && !add_answering_model(environment, &question, tier)) {
            return 0;
        }
    }
    return 1;
}
