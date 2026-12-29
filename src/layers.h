#ifndef LAYERS_H
#define LAYERS_H

#include <stddef.h>

#include "cJSON.h"
#include "program/program.h"
#include "spisor/value.h"

/**
 * @file
 * The layers of one session, the processes the user's plugins run in, and the front door one of them holds. One thread
 * opens, looks and closes, and a process has one session at a time: a second is refused.
 */

typedef enum layers_moment { LAYERS_OPENING, LAYERS_LEAVING } layers_moment;

/**
 * How the layers reach the program: a line with what the user can do about it, NULL for nothing, and whether it is over once
 * it was read; and whether a wait is to end. Either may come from a thread of the layers' own.
 */
typedef struct layers_voice {
    void *context;
    void (*say)(void *context, const char *line, const char *fix, int is_passing);
    int (*asks_to_stop)(void *context, layers_moment moment);
} layers_voice;

/**
 * The front door as the session found it, all of it the session's own. `why_missing` says why and what to do about it, naming
 * the program, NULL when that is not known. `address` is as the user is told it, NULL for one that declares no port;
 * `asked_address` has the secret of the session in it, NULL when that cannot be read; `config` and `access` are what the
 * front door says of its settings (runtime/config.h) in the version it ran when the session opened, NULL for nothing.
 */
typedef struct layers_front_door {
    int is_missing;
    const char *why_missing;
    const char *address;
    const char *asked_address;
    const char *authorization;
    const spisor_value *config;
    const spisor_value *access;
} layers_front_door;

typedef enum layers_outcome { LAYERS_FAILED, LAYERS_FORMED, LAYERS_STOPPED } layers_outcome;

typedef enum layers_standing {
    LAYERS_SERVES,
    LAYERS_AWAITED,
    LAYERS_STAYS_AWAY,
    /** Enabled without being there. */
    LAYERS_NOT_INSTALLED,
    /** Installed and enabled only after the session began. */
    LAYERS_INSTALLED_SINCE
} layers_standing;

/** A plugin the user enabled that offers what was asked for, or may, since what it offers cannot be read. */
typedef struct layers_offer {
    char *id;
    layers_standing standing;
} layers_offer;

typedef struct layers_offers {
    layers_offer *list;
    size_t count;
} layers_offers;

typedef struct session_layers session_layers;

/** An environment and the variables in it that a launch around this one left otherwise than the user had them. */
typedef struct layers_environment {
    cJSON *variables;
    /** Their names, an array of texts: that launch noted nothing else of them, since they may hold a secret. */
    cJSON *kept;
    /** Whether that launch's note cannot be read, so that every variable is as it left it. Told once, by the launch next in. */
    int is_note_unreadable;
} layers_environment;

/**
 * Has *users hold environment as the user has it, for layers_free_environment whatever comes back: each variable the note of
 * a launch around this one tells of (layers_add_note) that still holds what that set is as it was before it, or gone where
 * the user had none. What program and layers_add_note need of the note stays in it. 0 with *refusal set, or with it NULL when
 * memory runs out.
 */
int layers_users_environment(spisor_program *program, const cJSON *environment, layers_environment *users, cJSON **refusal);

void layers_free_environment(layers_environment *environment);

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
 * Adds to environment the note layers_users_environment of a launch inside this one goes by: every variable that differs in it
 * from users, the user's own, with both values, but of one in secrets, an array of names, the name alone. 0 with *refusal set,
 * or with it NULL when memory runs out. Every program in the session can read the note.
 */
int layers_add_note(spisor_program *program, cJSON *environment, const cJSON *users, const cJSON *secrets, cJSON **refusal);

/** Whether the variable called name is the note of layers_add_note. */
int layers_is_note(const char *name);

/**
 * Gives the layers back and waits for each to leave; nothing for NULL. Once the voice asks to stop it waits no longer, and
 * one that still saves ends in its own time.
 */
void layers_close(session_layers *layers);

#endif
