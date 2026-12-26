#ifndef ENVIRONMENT_MODELS_H
#define ENVIRONMENT_MODELS_H

#include "cJSON.h"

/** Where the user's model map is kept, as they are told it. */
#define MODEL_MAP_PLACE "the setting routing.modelMap of claude-code-proxy"

/**
 * What a launch learns of the user's model map: every model id of it that can be sent, each once, {slot: the model its
 * first entry names} for each slot handed, and {slot: the ids of the models beside it} for each slot that holds the
 * application's own login, whose models are never handed. Made with mapped_models_init, ended with mapped_models_end.
 */
typedef struct mapped_models {
    cJSON *ids;
    cJSON *primaries;
    cJSON *own_login;
} mapped_models;

/** 1, or 0 when memory runs out, *mapped to be ended either way. */
int mapped_models_init(mapped_models *mapped);

void mapped_models_end(mapped_models *mapped);

/**
 * The mapped model a request no slot was mapped for is meant for: the default slot's, else that of the first mapped one
 * of `tiers`, else of the first mapped slot of any name, borrowed; NULL when nothing is mapped.
 */
const char *fallback_model(const mapped_models *mapped, const cJSON *tiers);

/** The slot that model is the first of, borrowed; NULL when it is of a slot that hands nothing, or for no model. */
const char *fallback_slot(const mapped_models *mapped, const cJSON *tiers);

/** name_template with every {{TIER}} replaced by tier in upper case, freed; NULL when memory runs out. */
char *tier_variable(const char *name_template, const char *tier);

/**
 * Hands map, the user's stored model map (spisor/model_map.h), NULL for none: sets in `models` the variables `names` has
 * for each tier with an entry, every `{{TIER}}` in `tierModel` and `tierModelName` standing for the tier in upper case, to
 * the tier's own name, as the map has it, and, to show, its primary's stored `name`, else the model id; the `default` slot is
 * handed `default` under `model`. The front door answers the name of a slot with what the map holds for it at that request,
 * so a window that is open follows a map changed since. A slot holding the application's own login hands nothing, since that
 * login answers only the names the application itself asks for. *mapped, made by the caller, is filled.
 *
 * A fault in the map never stops the application starting: a map that is no object, a tier that is not letters, digits and
 * _ alone, a chain of any other shape, a model or name that cannot be sent, and a tier whose variable an earlier one already
 * set are each skipped with one line added to `warnings`; 0 when memory runs out.
 */
int hand_models(const cJSON *map, const cJSON *names, cJSON *models, mapped_models *mapped, cJSON *warnings);

#endif
