#include "environment/environment.h"

#include "claude.h"
#include "cli/refusal.h"
#include "environment/awaited.h"
#include "environment/carried_settings.h"
#include "environment/inner_claude.h"
#include "environment/lines.h"
#include "environment/listing.h"
#include "environment/layer_refusal.h"
#include "environment/no_front_door.h"
#include "environment/own_header.h"
#include "environment/own_proxy.h"
#include "environment/sizes.h"
#include "environment/tiers.h"
#include "environment/settings_layers.h"
#include "environment/settled_start.h"
#include "environment/uncounted_settings.h"
#include "environment/variables.h"
#include "environment/warnings.h"
#include "front_door.h"
#include "nothing_started.h"
#include "program/environment.h"
#include "text.h"

#define LISTING_DEADLINE_MILLISECONDS 10000
#define LEARNING_DEADLINE_MILLISECONDS 3000
#define UNREAD_CONSEQUENCE                                                                                            \
    ", and " CLAUDE_LABEL " may still find an address in it and go past " FRONT_DOOR_PLUGIN NOTHING_STARTED

static int is_anything_mapped(const mapped_models *mapped) {
    return cJSON_GetArraySize(mapped->ids) > 0 || cJSON_GetArraySize(mapped->own_login) > 0;
}

/** Has each size known already be what the listing says now, whether its model is mapped or not; 0 when memory runs out. */
static int renew_known(const cJSON *listing, cJSON *known, int *is_changed) {
    int is_whole;
    cJSON *ids = ids_of_known(known);
    int is_renewed = ids != NULL && note_sizes(listing, ids, known, is_changed, &is_whole);
    cJSON_Delete(ids);
    return is_renewed;
}

/**
 * Keeps the sizes the listing holds of the mapped models for later starts, with those of models mapped before, but for the
 * gone ones, whose size would count as that of a model an awaited provider may offer; 0 when memory runs out.
 */
static int keep_listed(const claude_session *session, const cJSON *listing, claude_models *models) {
    int is_changed = 0;
    int is_renewed = 0;
    if (!renew_known(listing, models->known, &is_renewed)) {
        return 0;
    }
    if (!note_sizes(listing, models->mapped.ids, models->known, &is_changed, &models->is_whole)) {
        return 0;
    }
    int forgot = listing != NULL &&
                 forget_gone_sizes(models->known, listing, models->mapped.ids, session->providers.is_any_absent);
    if (is_changed || is_renewed || forgot) {
        keep_sizes(session->cache, session->loader_id, models->known);
    }
    return 1;
}

/** Has the limits count what an awaited provider may offer, the last of the ids of *models then; 0 when memory runs out. */
static int count_awaited(const session_facts *facts, session_models *answering, claude_models *models) {
    int sure_count = cJSON_GetArraySize(models->mapped.ids);
    int is_counted = count_awaited_models(&facts->sizes, answering);
    models->awaited_count = cJSON_GetArraySize(models->mapped.ids) - sure_count;
    return is_counted;
}

/** Adds the tiers left out, whose models set the limits, and then those limits. */
static int add_tiers_first(const session_facts *facts, const char *asked_address, session_models *answering,
                           claude_models *models, cJSON *environment) {
    return (facts->sizes.listing == NULL || (add_unmapped_tiers(environment, asked_address, &facts->sizes, answering) &&
                                             count_awaited(facts, answering, models))) &&
           add_session_variables(environment, facts, models->lines);
}

/** Adds the limits, which only what the user mapped sets, and then the tiers left out, weighed against them. */
static int add_limits_first(const session_facts *facts, const char *asked_address, session_models *answering,
                            cJSON *environment, cJSON *lines) {
    return add_session_variables(environment, facts, lines) &&
           (facts->sizes.listing == NULL || add_unmapped_tiers(environment, asked_address, &facts->sizes, answering));
}

/**
 * Adds what the front door is asked for: the tiers left out and the limits; 0 when memory runs out. It is not asked while
 * nothing is mapped and every provider is still awaited, since it then passes a question on, as it does without providers.
 */
static int add_asked(const claude_session *session, claude_models *models, cJSON *environment) {
    const session_providers *providers = &session->providers;
    session_models answering = {models->mapped.ids, fallback_model(&models->mapped), 0, providers->awaited, 0, 0, 0,
                                models->mapped.own_login, fallback_slot(&models->mapped)};
    int is_alone = providers->awaited != NULL && !providers->is_any_ready && answering.fallback == NULL;
    const char *asked_address = is_alone ? NULL : session->door.asked_address;
    cJSON *listing = is_alone ? cJSON_CreateObject() : front_door_listing(asked_address, LISTING_DEADLINE_MILLISECONDS);
    session_facts facts = {&answering, {listing, models->known}, session->address, 1, session->settings,
                           is_handed_placeholder(environment, &session->door)};
    int is_added = (answering.fallback == NULL
                        ? add_tiers_first(&facts, asked_address, &answering, models, environment)
                        : add_limits_first(&facts, asked_address, &answering, environment, models->lines)) &&
                   warn_of_awaited(environment, &answering, models->lines) && keep_listed(session, listing, models);
    models->is_open = answering.is_open;
    cJSON_Delete(listing);
    return is_added;
}

/** Adds what a session needs that asks the front door nothing; 0 when memory runs out. */
static int add_unasked(const claude_session *session, claude_models *models, cJSON *environment) {
    session_models answering = {models->mapped.ids, NULL, 0, NULL, 0, 0, 0, models->mapped.own_login, NULL};
    session_facts facts = {&answering, {NULL, NULL}, NULL, session->providers.is_any_enabled, session->settings,
                           is_handed_placeholder(environment, &session->door)};
    return add_session_variables(environment, &facts, models->lines);
}

/**
 * Adds to environment what this session needs; 0 when memory runs out.
 *
 * @implNote Until the user maps a model their own login answers, whose service knows Claude Code's own names for its
 * models and no other, so the front door is not asked then.
 */
static int add_session(const claude_session *session, claude_models *models, cJSON *environment) {
    int is_mapped = is_anything_mapped(&models->mapped);
    int is_asked = is_mapped && session->providers.is_any_enabled;
    return (is_asked ? add_asked(session, models, environment) : add_unasked(session, models, environment)) &&
           (!is_mapped || warn_of_vendor(session->loader_id, &session->providers, models->lines)) &&
           (!is_handed_placeholder(environment, &session->door) ||
            warn_of_missing_login(models->mapped.own_login, models->is_bare, models->lines));
}

/** Has environment hold the login called name as settled has it, where the settings emptied it; 0 when memory runs out. */
static int settle_login(cJSON *environment, const cJSON *settled, const char *name) {
    const char *login = spisor_program_variable(settled, name);
    return login == NULL || spisor_program_set_variable(environment, name, login);
}

/**
 * Has Claude Code take whom it asks from its variables alone where it is handed the placeholder; 0 when memory runs out.
 *
 * @implNote Not with a login of the user's own, which it would not find then. One an outer launch set is taken away.
 */
static int decide_host(cJSON *environment, const cJSON *settled, int is_placeholder) {
    if (is_placeholder) {
        return settle_login(environment, settled, CLAUDE_KEY_VARIABLE) && settle_login(environment, settled, CLAUDE_LOGIN_TOKEN_VARIABLE) &&
               spisor_program_set_variable(environment, CLAUDE_HOST_VARIABLE, "1");
    }
    return spisor_program_variable(environment, CLAUDE_HOST_VARIABLE) == NULL ||
           spisor_program_set_variable(environment, CLAUDE_HOST_VARIABLE, "");
}

/** Tells the user what of layers does not count, and which of their hooks finds no login; 0 when memory runs out. */
static int tell_of_settings(const claude_session *session, const cJSON *layers, const settled_start *start, cJSON *lines) {
    cJSON *uncounted = uncounted_by(start, session->environment, layers);
    int is_told = tell_uncounted(uncounted, lines) && (!start->is_placeholder || warn_of_inner_claude(layers, lines));
    cJSON_Delete(uncounted);
    return is_told;
}

/** The environment of start with the map's models handed over it; NULL when memory runs out. */
static cJSON *with_models(const claude_session *session, const cJSON *layers, const settled_start *start, claude_models *models) {
    cJSON *handed = cJSON_CreateObject();
    int is_handed = handed != NULL && hand_models(session->map, handed, &models->mapped, models->lines);
    cJSON *environment = is_handed ? environment_with(start->through, handed) : NULL;
    cJSON_Delete(handed);
    if (environment != NULL && !(carry_settings(environment, layers, start->is_placeholder) &&
                                 decide_host(environment, start->variables, start->is_placeholder) &&
                                 tell_of_settings(session, layers, start, models->lines))) {
        cJSON_Delete(environment);
        return NULL;
    }
    return environment;
}

/** The user's environment with the front door and the map's models handed over it; NULL as claude_environment. */
static cJSON *with_front_door(const claude_session *session, const cJSON *layers, claude_models *models, cJSON **refusal) {
    settled_start start;
    int may_start = settled_start_init(&start, session, layers, models->lines, refusal);
    models->is_bare = start.is_bare;
    cJSON *environment = may_start ? with_models(session, layers, &start, models) : NULL;
    settled_start_end(&start);
    return environment;
}

/** The settings of session; NULL as claude_settings_layers, with *refusal saying what it means for the start. */
static cJSON *layers_to_start_with(const claude_session *session, cJSON **refusal) {
    cJSON *layers = claude_settings_layers(session, refusal);
    if (layers == NULL && *refusal != NULL) {
        const char *message[] = {json_text(*refusal, "message"), UNREAD_CONSEQUENCE};
        size_t count = sizeof message / sizeof *message;
        const char *fix = json_text(*refusal, "fix");
        cJSON *whole = cJSON_IsTrue(member(*refusal, "isManaged")) ? managed_refusal(message, count, fix) : cli_refusal(message, count, fix);
        cJSON_Delete(*refusal);
        *refusal = whole;
    }
    return layers;
}

cJSON *claude_environment(const claude_session *session, claude_models *models, cJSON **refusal) {
    *refusal = NULL;
    *models = (claude_models){{NULL, NULL, NULL}, known_sizes(session->cache, session->loader_id), cJSON_CreateArray(), 1, 0, 0, 0, NULL};
    int is_ready = mapped_models_init(&models->mapped) && models->known != NULL && models->lines != NULL;
    if (!is_ready) {
        return NULL;
    }
    if (!has_front_door(session)) {
        *refusal = no_front_door_refusal(session);
        return NULL;
    }
    cJSON *layers = layers_to_start_with(session, refusal);
    cJSON *environment = layers == NULL ? NULL : with_front_door(session, layers, models, refusal);
    models->given_settings = take_given_settings(layers);
    cJSON_Delete(layers);
    if (environment != NULL && !(pass_proxy_by(environment) && tell_upstream(environment, session->upstream) &&
                                 add_session(session, models, environment))) {
        cJSON_Delete(environment);
        return NULL;
    }
    return environment;
}

/** Has the models that answer the tiers by now, whoever joined since included, be those of *models; 0 when memory runs out. */
static int ask_tiers_again(const claude_session *session, const cJSON *listing, claude_models *models) {
    cJSON *ignored = cJSON_CreateObject();
    session_models answering = {cJSON_CreateArray(), NULL, 0, NULL, 0, 0, 0, models->mapped.own_login, NULL};
    model_sizes sizes = {listing, NULL};
    int is_asked = ignored != NULL && answering.ids != NULL &&
                   add_unmapped_tiers(ignored, session->door.asked_address, &sizes, &answering);
    cJSON_Delete(ignored);
    cJSON_Delete(models->mapped.ids);
    models->mapped.ids = answering.ids;
    return is_asked;
}

/** Has the ids of *models be without those an awaited provider only might have offered, as it now says what it offers. */
static void leave_out_awaited(claude_models *models) {
    for (; models->awaited_count > 0; models->awaited_count--) {
        cJSON_DeleteItemFromArray(models->mapped.ids, cJSON_GetArraySize(models->mapped.ids) - 1);
    }
}

/** @implNote With no provider there the front door would pass the question on, so there is nobody to ask. */
void claude_learn_sizes(const claude_session *session, claude_models *models) {
    int is_known = models->is_whole && !models->is_open;
    if (session->door.asked_address == NULL || is_known || !session->providers.is_any_ready) {
        return;
    }
    cJSON *listing = front_door_listing(session->door.asked_address, LEARNING_DEADLINE_MILLISECONDS);
    leave_out_awaited(models);
    if (listing != NULL && (!models->is_open || ask_tiers_again(session, listing, models))) {
        (void)keep_listed(session, listing, models);
    }
    cJSON_Delete(listing);
}

void claude_models_end(claude_models *models) {
    cJSON_Delete(models->known);
    cJSON_Delete(models->lines);
    cJSON_Delete(models->given_settings);
    mapped_models_end(&models->mapped);
}
