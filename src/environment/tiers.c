#include "environment/tiers.h"

#include <string.h>

#include "environment/listing.h"
#include "environment/models.h"
#include "environment/variables.h"
#include "spisor/allocation.h"
#include "text.h"
#include "user_environment.h"

#define ANSWER_DEADLINE_MILLISECONDS 3000

/** What a tier left out is asked and weighed with. */
typedef struct tier_question {
    const cJSON *variables;
    const char *base_url;
    const model_sizes *sizes;
    session_models *models;
} tier_question;

static int is_own(const char *model, const char *own_models) {
    return own_models != NULL && strncmp(model, own_models, strlen(own_models)) == 0;
}

/** The longest reply a request of the session may ask for: the limit set for it, else the smallest a mapped model states. */
static double reply_limit(const cJSON *environment, const cJSON *declared, const tier_question *question) {
    const char *name = json_text(member(declared, "output"), "variable");
    double limit = name == NULL ? 0 : token_count(environment, name);
    const cJSON *id;
    if (limit > 0) {
        return limit;
    }
    cJSON_ArrayForEach(id, question->models->ids) {
        double output = told_size(question->sizes, declared, id->valuestring).output;
        limit = output > 0 && (limit == 0 || output < limit) ? output : limit;
    }
    return limit;
}

/** Whether a model the user did not map is known to take every request the session's limits allow. */
static int reaches_limits(const cJSON *environment, const tier_question *question, const char *model) {
    const cJSON *declared = member(question->variables, "window");
    if (declared == NULL) {
        return 1;
    }
    smallest_model size = told_size(question->sizes, declared, model);
    double window = token_count(environment, json_text(declared, "variable"));
    return window > 0 && size.window >= window &&
           (size.output == 0 || size.output >= reply_limit(environment, declared, question));
}

/** The model to hand a tier that `answering` would answer: itself, or the fallback for one too small and not mapped. */
static const char *model_to_hand(const cJSON *environment, const tier_question *question, const char *answering) {
    const session_models *models = question->models;
    return models->fallback == NULL || holds_text(models->ids, answering) || reaches_limits(environment, question, answering)
               ? answering
               : models->fallback;
}

/** Sets the variable name_template names for tier to model unless it is set; 0 when memory runs out. */
static int add_tier_variable(cJSON *environment, const char *name_template, const char *tier, const char *model) {
    char *name = name_template == NULL ? NULL : tier_variable(name_template, tier);
    int added = name_template == NULL ||
                (name != NULL && (environment_holds(environment, name) || cJSON_AddStringToObject(environment, name, model) != NULL));
    spisor_memory_release(name);
    return added;
}

/** Sets tier's variables unless they are set, to what it is asked by and what is shown; 0 when memory runs out. */
static int name_tier(cJSON *environment, const tier_question *question, const char *tier, const char *asked, const char *shown) {
    return add_tier_variable(environment, json_text(question->variables, "tierModel"), tier, asked) &&
           add_tier_variable(environment, json_text(question->variables, "tierModelName"), tier, shown);
}

static int holds_own_login(const session_models *models) {
    return cJSON_GetArraySize(models->own_login) > 0;
}

/** Whether what answers tier may be the own login, by its own slot, matched whatever its case, or by the default one. */
static int may_reach_own_login(const session_models *models, const char *tier) {
    return cJSON_GetObjectItem(models->own_login, tier) != NULL ||
           cJSON_GetObjectItemCaseSensitive(models->own_login, "default") != NULL;
}

static int is_left_open(const session_models *models) {
    return models->awaited != NULL && models->fallback == NULL && !holds_own_login(models);
}

static int note_answering(session_models *models, const char *model) {
    return holds_text(models->ids, model) || add_text_to(models->ids, model);
}

/** Leaves tier to the front door, what answers it now, NULL for nothing, counting all the same. */
static int leave_open(cJSON *environment, const tier_question *question, const char *tier, const char *answering) {
    question->models->is_open = 1;
    return name_tier(environment, question, tier, tier, tier) &&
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
static int hand_tier(cJSON *environment, const tier_question *question, const char *tier, const char *answering) {
    session_models *models = question->models;
    const char *model = model_to_hand(environment, question, answering);
    models->are_settled = models->awaited != NULL;
    return name_tier(environment, question, tier, asked_by(models, tier, answering, model), model) &&
           (models->fallback != NULL || note_answering(models, model));
}

static int add_answering_model(cJSON *environment, const tier_question *question, const char *tier) {
    cJSON *answer = question->base_url == NULL
                        ? NULL
                        : front_door_model(question->base_url, json_text(question->variables, "listing"), tier,
                                             ANSWER_DEADLINE_MILLISECONDS);
    const char *model = json_text(answer, "id");
    int added = 1;
    if (model != NULL && is_own(model, json_text(question->variables, "ownModels"))) {
        question->models->has_own = 1;
    } else if (is_left_open(question->models)) {
        added = leave_open(environment, question, tier, model != NULL && is_sendable_text(model) ? model : NULL);
    } else if (model != NULL && is_sendable_text(model)) {
        added = hand_tier(environment, question, tier, model);
    }
    cJSON_Delete(answer);
    return added;
}

int add_unmapped_tiers(cJSON *environment, const cJSON *standard, const char *base_url,
                            const model_sizes *sizes, session_models *models) {
    const cJSON *variables = member(member(member(standard, "application"), "proxy"), "modelVariables");
    tier_question question = {variables, base_url, sizes, models};
    const cJSON *tier;
    models->has_own = models->has_own || holds_own_login(models);
    cJSON_ArrayForEach(tier, member(variables, "tiers")) {
        char *name = tier_variable(json_text(variables, "tierModel"), tier->valuestring);
        int is_left_out = name != NULL && !environment_holds(environment, name) && !may_reach_own_login(models, tier->valuestring);
        int failed = name == NULL ||
                     (is_left_out && !add_answering_model(environment, &question, tier->valuestring));
        spisor_memory_release(name);
        if (failed) {
            return 0;
        }
    }
    return 1;
}
