#ifndef MODEL_CHOICES_H
#define MODEL_CHOICES_H

#include <stddef.h>

#include "cJSON.h"
#include "forebay/routing.h"
#include "runtime/config.h"

/** What the models are read from and written through, and what a session knows of them, all of it borrowed. */
typedef struct model_place {
    const forebay_routing_definition *flow;
    const runtime_config_definition *config;
    /** The front door, whose settings hold the user's map. */
    const runtime_config_plugin *front_door;
    /** As model_question has them (model_answers.h). */
    const cJSON *providers;
    int has_own_login;
} model_place;

/**
 * What the user chose for Claude Code's four tiers and who answers each now: {slots, isAnyChosen, doubt}. A slot is {name,
 * stored, chain, answeredBy, provider, model, answer}: `stored` is its part of the map, for change_models, and an empty array
 * where nothing is chosen; `chain` its entries in their order, {isOwnLogin, provider, model, name, standing}, `standing`
 * being `there`, `gone` for a model nobody offers any more, or `unknown` while its provider has not said; `answeredBy`,
 * `provider` and `model` are as in model_answers.h, and `answer` is what the user knows that model as. `isAnyChosen` counts
 * a choice for `default` too. `doubt` is why it cannot be told what they chose, null when it can. The caller frees it; NULL
 * with *refusal set when the settings or the map cannot be read, and with it NULL when memory runs out.
 */
cJSON *model_choices(const model_place *place, cJSON **refusal);

/** One change of the chain of a slot. */
typedef struct model_change {
    /** The name of a tier. */
    const char *slot;
    /** The slot's `stored` as the page showed it. */
    const cJSON *seen;
    /** The place in the chain, its length for one more behind it. */
    size_t at;
    /** What goes there in place of what is there, {provider, model, name} or MODEL_OWN_LOGIN; NULL takes out what is there. */
    const cJSON *entry;
    /** The `doubt` the page showed, NULL for none. */
    const char *doubt;
} model_change;

/** The user's own login as an entry of a chain, freed by the caller; NULL when memory runs out. */
cJSON *model_own_login(void);

/** What model_choices would answer after change, which nothing is written of; NULL as model_choices. */
cJSON *model_choices_after(const model_place *place, const model_change *change, cJSON **refusal);

/**
 * Makes change, where the slot still holds what the page saw: {isChanged, choices}, `choices` as they are afterwards.
 * Where it holds something else by now, or what was chosen is in a doubt the page did not show, nothing is written and
 * `isChanged` is false, so the page shows what is there and the user decides again. A model stands in a chain once, so
 * one chosen again moves. Every other slot stays. NULL as model_choices, and when the change is refused.
 *
 * @implNote The `config` service takes no word of what was seen, so another program that writes the map between the look
 * and the write, which follow each other at once, loses its change.
 */
cJSON *change_models(const model_place *place, const model_change *change, cJSON **refusal);

#endif
