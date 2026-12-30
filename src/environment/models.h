#ifndef ENVIRONMENT_MODELS_H
#define ENVIRONMENT_MODELS_H

#include "cJSON.h"

/**
 * What a launch learns of the user's model map, each model by its full id (environment/full_id.h): every one of it that
 * can be sent, once, {slot: the model its first entry names} for each slot handed, and {slot: the models beside it} for each slot that holds the
 * user's own login, whose models are never handed. Made with mapped_models_init, ended with mapped_models_end.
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
 * The mapped model a request no slot was mapped for is meant for: the default slot's, else that of the first mapped tier,
 * borrowed; NULL when nothing is mapped.
 */
const char *fallback_model(const mapped_models *mapped);

/** The slot that model is the first of; NULL when it is of a slot that hands nothing, or for no model. */
const char *fallback_slot(const mapped_models *mapped);

/**
 * Hands map, the user's stored model map (model_map/model_map.h), NULL for none: sets in `models` the variables of each
 * tier with an entry, to the tier's own name and, to show, its first entry's stored `name`, else the model id; and for the
 * `default` slot the one of the model Claude Code starts with, to `default`. The front door answers the name of a slot with
 * what the map holds for it at that request, so a window that is open follows a map changed since. A slot holding the user's
 * own login hands nothing, since that login answers only the names Claude Code itself asks for. *mapped is filled.
 *
 * A slot of any other name sets no variable, with a line that says so, and is in *mapped all the same: the front door
 * serves it, and takes the first slot that holds something for whatever nobody mapped.
 *
 * A fault in the map never stops Claude Code starting: a map that is no object, a slot that is
 * there twice, a chain of any other shape, and a provider, model or name that cannot be sent are each skipped with one line added to
 * `warnings`; 0 when memory runs out.
 */
int hand_models(const cJSON *map, cJSON *models, mapped_models *mapped, cJSON *warnings);

#endif
