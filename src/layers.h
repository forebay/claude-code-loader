#ifndef LAYERS_H
#define LAYERS_H

#include <stddef.h>

#include "cJSON.h"
#include "program/program.h"

/** @file The layers of one session, the processes the user's plugins run in, and the front door one of them holds. */

typedef enum layers_moment { LAYERS_OPENING, LAYERS_LEAVING } layers_moment;

/** How the layers reach the program: any thread may say a line, and each wait asks whether it is to end. */
typedef struct layers_voice {
    void *context;
    void (*say)(void *context, const char *text);
    int (*asks_to_stop)(void *context, layers_moment moment);
} layers_voice;

/**
 * The front door as the session found it, the texts the session's own. `why_missing` may be NULL for one that is missing
 * too. `address` is as the user is told it, NULL for one that declares no port; `asked_address` has the secret of the session in
 * it, NULL when that cannot be read; `manifest` is the plugin.json of the version that serves.
 */
typedef struct layers_front_door {
    int is_missing;
    const char *why_missing;
    const char *address;
    const char *asked_address;
    const char *authorization;
    const char *manifest;
} layers_front_door;

typedef enum layers_standing {
    LAYERS_SERVES,
    LAYERS_AWAITED,
    LAYERS_STAYS_AWAY,
    LAYERS_NOT_INSTALLED,
    /** Installed and enabled only after the session began. */
    LAYERS_INSTALLED_SINCE
} layers_standing;

/** A plugin the user enabled that offers what was asked for. */
typedef struct layers_offer {
    char *id;
    layers_standing standing;
} layers_offer;

typedef struct layers_offers {
    layers_offer *list;
    size_t count;
} layers_offers;

typedef struct session_layers session_layers;

/** environment without what a launch around this one set, freed by the caller; NULL when memory runs out. */
cJSON *layers_users_environment(const cJSON *environment);

/**
 * Forms the layers of program's session, or joins those of another window, for the user of environment. Waits until they
 * serve or voice, which has to outlive the session, asks to stop: 1 with *layers for layers_close; 0 with none left behind
 * and *refusal set, or with it NULL when memory ran out or it was asked to stop.
 */
int layers_open(spisor_program *program, const cJSON *environment, const layers_voice *voice, session_layers **layers,
                cJSON **refusal);

const layers_front_door *layers_door(const session_layers *layers);

/** Has the layers last as long as the process pid, also when this program is killed. */
void layers_hold_for(session_layers *layers, double pid);

/** How each plugin that offers capability stands now, for layers_free_offers whatever comes back; 0 when memory runs out. */
int layers_look(session_layers *layers, const char *capability, layers_offers *offers);

void layers_free_offers(layers_offers *offers);

/**
 * Adds to environment what a launch inside this one has to know: what it holds that before, the user's own, does not,
 * and told, the lines the user was told; 0 when memory runs out.
 */
int layers_add_note(cJSON *environment, const cJSON *before, const cJSON *told);

/** Gives the layers back, each its time to leave unless the voice asks to stop; nothing for NULL. */
void layers_close(session_layers *layers);

#endif
