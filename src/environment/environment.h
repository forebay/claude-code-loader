#ifndef ENVIRONMENT_ENVIRONMENT_H
#define ENVIRONMENT_ENVIRONMENT_H

#include "cJSON.h"
#include "environment/models.h"
#include "environment/session.h"

/**
 * The models that can answer a session, made by claude_environment and ended with claude_models_end: those of `mapped`,
 * whose ids hold the ones that answer the tiers when the user mapped none, and as the last `awaited_count` those only known of
 * earlier starts that an awaited provider may offer, the sizes `known` of them, the `lines` the user
 * is to be told, whether the front door had listed every one of them, and whether tiers were left to it as a provider was
 * awaited, whose models are then known only once it joined (environment/tiers.h), whether Claude Code is in bare mode, and all that the
 * `--settings` of the user holds, NULL for none, which Claude Code is to get in session_settings.
 */
typedef struct claude_models {
    mapped_models mapped;
    cJSON *known;
    cJSON *lines;
    int is_whole;
    int is_open;
    int awaited_count;
    int is_bare;
    cJSON *given_settings;
} claude_models;

/**
 * The environment Claude Code starts with: the user's own with the front door under the names Claude Code reads
 * (environment/address.h), the models of the user's map, what their settings
 * set of whom it asks (environment/carried_settings.h), the tiers that map leaves out (environment/tiers.h) and what else
 * the session needs (environment/variables.h). Fills *models either way. NULL with *refusal set when the session has no
 * front door's address or no token to sign in there with, when an address of the user's stands against the front door's
 * (environment/users_address.h), when a variable has Claude Code ask another service (environment/other_service.h), when a
 * proxy of the user's cannot be kept from it (environment/own_proxy.h), when settings drop what tells the front door where the
 * user's own login may go (environment/own_header.h), or when settings empty the only token there is
 * (environment/emptied_token.h), and with it NULL when memory runs out.
 *
 * @implNote Without that address Claude Code would send every prompt to its own service, whatever the user chose.
 */
cJSON *claude_environment(const claude_session *session, claude_models *models, cJSON **refusal);

/**
 * Asks the front door once more, while session still holds it and with its providers as they are by now, for the size of a
 * model it had not listed when Claude Code started, and keeps it for the next start, without the sizes of models that
 * are gone; nothing when it had listed them all.
 */
void claude_learn_sizes(const claude_session *session, claude_models *models);

void claude_models_end(claude_models *models);

#endif
