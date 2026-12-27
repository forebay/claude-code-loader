#include "layers.h"

#include "claude.h"
#include "cli/refusal.h"
#include "nothing_started.h"

/**
 * @file
 * The service that forms layers is not in this version, so no session opens, and without one nothing below is reached;
 * each then answers as if it had failed.
 */

cJSON *layers_users_environment(const cJSON *environment) {
    return cJSON_Duplicate(environment, 1);
}

layers_outcome layers_open(spisor_program *program, const cJSON *environment, const layers_voice *voice, session_layers **layers,
                           cJSON **refusal) {
    static const char *const MISSING = "this version cannot start " CLAUDE_LABEL
                                       ": the part that starts your plugins, which " CLAUDE_LABEL
                                       " is reached through, is not in it" NOTHING_STARTED;
    (void)program, (void)environment, (void)voice;
    *layers = NULL;
    *refusal = cli_refusal(&MISSING, 1, "install a later version of claude-code-loader");
    return LAYERS_FAILED;
}

const layers_front_door *layers_door(const session_layers *layers) {
    static const layers_front_door NONE = {1, NULL, NULL, NULL, NULL, NULL};
    (void)layers;
    return &NONE;
}

void layers_hold_for(session_layers *layers, double pid) {
    (void)layers, (void)pid;
}

int layers_look(session_layers *layers, const char *capability, layers_offers *offers) {
    (void)layers, (void)capability;
    *offers = (layers_offers){NULL, 0};
    return 0;
}

void layers_free_offers(layers_offers *offers) {
    (void)offers;
}

int layers_add_note(cJSON *environment, const cJSON *before) {
    (void)environment, (void)before;
    return 0;
}

void layers_close(session_layers *layers) {
    (void)layers;
}
