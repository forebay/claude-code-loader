#ifndef LAYERS_H
#define LAYERS_H

#include <stddef.h>

#include "cJSON.h"
#include "program/program.h"

/**
 * @file
 * The layers of one session, the processes the user's plugins run in, and the front door one of them holds. One thread
 * opens, looks and closes, and a process has one session at a time: a second is refused.
 */

typedef enum layers_moment { LAYERS_OPENING, LAYERS_LEAVING } layers_moment;

/** How the layers reach the program: a line, and whether a wait is to end. Either may come from a thread of the layers' own. */
typedef struct layers_voice {
    void *context;
    void (*say)(void *context, const char *text);
    int (*asks_to_stop)(void *context, layers_moment moment);
} layers_voice;

/**
 * The front door as the session found it, the texts the session's own. `why_missing` says why and what to do about it, naming
 * the program, NULL when that is not known. `address` is as the user is told it, NULL for one that declares no port; `asked_address` has the secret of the session in
 * it, NULL when that cannot be read; `manifest` is the plugin.json of the version it
 * ran when the session opened.
 */
typedef struct layers_front_door {
    int is_missing;
    const char *why_missing;
    const char *address;
    const char *asked_address;
    const char *authorization;
    const char *manifest;
} layers_front_door;

typedef enum layers_outcome { LAYERS_FAILED, LAYERS_FORMED, LAYERS_STOPPED } layers_outcome;

typedef enum layers_standing {
    LAYERS_SERVES,
    LAYERS_AWAITED,
    LAYERS_STAYS_AWAY,
    /** Enabled without being there, so whether it offers what was asked for is not known. */
    LAYERS_NOT_INSTALLED,
    /** Installed and enabled only after the session began. */
    LAYERS_INSTALLED_SINCE
} layers_standing;

/** A plugin the user enabled that offers what was asked for, or may. */
typedef struct layers_offer {
    char *id;
    layers_standing standing;
} layers_offer;

typedef struct layers_offers {
    layers_offer *list;
    size_t count;
} layers_offers;

typedef struct session_layers session_layers;

/**
 * environment as the user has it, freed by the caller; NULL when memory runs out: each variable the note of a launch around
 * this one names (layers_add_note) that still holds what that set is as it was before it, or gone where the user had none.
 */
cJSON *layers_users_environment(const cJSON *environment);

/**
 * Forms the layers of program's session, or joins those of another window, for the user of environment. Waits until they
 * serve or voice, which has to outlive the session, asks to stop. LAYERS_FORMED comes with *layers for layers_close; with the
 * other two this process holds none, and those another window holds stay. LAYERS_FAILED sets *refusal, or leaves it NULL when
 * memory ran out; LAYERS_STOPPED leaves it NULL.
 */
layers_outcome layers_open(spisor_program *program, const cJSON *environment, const layers_voice *voice, session_layers **layers,
                           cJSON **refusal);

const layers_front_door *layers_door(const session_layers *layers);

/** Has the layers last as long as the process pid, also when this program is killed. */
void layers_hold_for(session_layers *layers, double pid);

/** How each plugin that offers capability stands now, for layers_free_offers whatever comes back; 0 when memory runs out. */
int layers_look(session_layers *layers, const char *capability, layers_offers *offers);

void layers_free_offers(layers_offers *offers);

/**
 * Adds to environment the note layers_users_environment of a launch inside this one goes by: every variable it holds that
 * before, the user's own, has not or has otherwise, with its value there; 0 when memory runs out. Every program in the
 * session can read the note and it is told of both as they are, so the caller leaves no difference that is a secret.
 */
int layers_add_note(cJSON *environment, const cJSON *before);

/**
 * Gives the layers back and waits for each to leave; nothing for NULL. Once the voice asks to stop it waits no longer, and
 * one that still saves ends in its own time.
 */
void layers_close(session_layers *layers);

#endif
