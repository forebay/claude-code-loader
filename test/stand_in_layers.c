#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "layers.h"

#include "environment/managed_settings.h"
#include "managed_here.h"
#include "cli/refusal.h"
#include "program/environment.h"
#include "spisor/allocation.h"
#include "spisor/json_value.h"
#include "stand_in_signals.h"
#include "system.h"
#include "text.h"

/**
 * @file
 * Layers in name only: the front door is what `door.json` says, the plugins are what `offers.json` says, `layers.opening`
 * `layers.noting` and `layers.leaving` hold them, and `layers.log` tells what they were asked for.
 */

#define LOG "layers.log"
/**
 * {<name>: {set, before}} of what the launch around this one set, `before` missing where the user had none, and {<name>: {}}
 * for a secret; anything else cannot be read.
 */
#define NOTE "STAND_IN_NOTE"

struct session_layers {
    const layers_voice *voice;
    cJSON *door_json;
    spisor_value_tree config;
    spisor_value_tree access;
    layers_front_door door;
};

static void note(const char *line) {
    signal_path path = signal_named(LOG);
    (void)spisor_append_file(path.text, (const uint8_t *)line, strlen(line));
}

static void remove_variable(cJSON *environment, const char *name) {
    if (IS_WINDOWS) {
        cJSON_DeleteItemFromObject(environment, name);
    } else {
        cJSON_DeleteItemFromObjectCaseSensitive(environment, name);
    }
}

static int is_stopped_opening(void *context) {
    const layers_voice *voice = context;
    return voice->asks_to_stop(voice->context, LAYERS_OPENING);
}

static int is_stopped_leaving(void *context) {
    const layers_voice *voice = context;
    return voice->asks_to_stop(voice->context, LAYERS_LEAVING);
}

/** Has users hold what they had under the name of noted, unless it was changed since. */
static void take_back(cJSON *users, const cJSON *noted) {
    const char *value = spisor_program_variable(users, noted->string);
    const char *before = json_text(noted, "before");
    if (noted->child == NULL || value == NULL || strcmp(value, json_text(noted, "set")) != 0) {
        return;
    }
    remove_variable(users, noted->string);
    if (before != NULL) {
        cJSON_AddStringToObject(users, noted->string, before);
    }
}

int layers_users_environment(spisor_program *program, const cJSON *environment, layers_environment *users, cJSON **refusal) {
    const char *text = spisor_program_variable(environment, NOTE);
    cJSON *note_of_outer = text == NULL ? NULL : cJSON_Parse(text);
    const cJSON *noted;
    (void)program;
    *refusal = NULL;
    *users = (layers_environment){cJSON_Duplicate(environment, 1), cJSON_CreateArray(), text != NULL && note_of_outer == NULL};
    cJSON_ArrayForEach(noted, note_of_outer) {
        take_back(users->variables, noted);
        if (noted->child == NULL) {
            (void)add_text_to(users->kept, noted->string);
        }
    }
    cJSON_Delete(note_of_outer);
    return 1;
}

void layers_free_environment(layers_environment *environment) {
    cJSON_Delete(environment->variables);
    cJSON_Delete(environment->kept);
}

/** What door says of its settings under name, in tree; NULL for nothing. */
static const spisor_value *described(const cJSON *door, const char *name, spisor_value_tree *tree) {
    const cJSON *said = member(door, name);
    *tree = (spisor_value_tree)SPISOR_INIT(spisor_value_tree);
    return said != NULL && spisor_value_of_json(said, tree) == SPISOR_OK ? &tree->root : NULL;
}

layers_outcome layers_open(spisor_program *program, const cJSON *environment, const layers_voice *voice, session_layers **layers,
                           cJSON **refusal) {
    static const char *const FAILED = "the layers do not form";
    (void)program, (void)environment;
    *layers = NULL;
    *refusal = NULL;
    note("open\n");
    if (!hold_while_signalled("layers.opening", is_stopped_opening, (void *)voice)) {
        note("stopped\n");
        return LAYERS_STOPPED;
    }
    if (is_signalled("layers.fail")) {
        *refusal = cli_refusal(&FAILED, 1, "try again");
        return LAYERS_FAILED;
    }
    session_layers *opened = spisor_memory_allocate(sizeof *opened);
    cJSON *door = signalled_json("door.json");
    opened->voice = voice;
    opened->door_json = door;
    opened->door = (layers_front_door){.is_missing = cJSON_IsTrue(member(door, "isMissing")),
                                       .why_missing = json_text(door, "whyMissing"),
                                       .address = json_text(door, "address"),
                                       .asked_address = json_text(door, "askedAddress"),
                                       .authorization = json_text(door, "authorization"),
                                       .config = described(door, "config", &opened->config),
                                       .access = described(door, "access", &opened->access)};
    voice->say(voice->context, "a line of the layers", "what to do about it", 0);
    voice->say(voice->context, "a line that passes", NULL, 1);
    *layers = opened;
    return LAYERS_FORMED;
}

const layers_front_door *layers_door(const session_layers *layers) {
    return &layers->door;
}

void layers_hold_for(session_layers *layers, double pid) {
    char line[64];
    (void)layers;
    snprintf(line, sizeof line, "held for %.0f\n", pid);
    note(line);
}

static char *copy_of(const char *text) {
    char *copy = spisor_memory_allocate(strlen(text) + 1);
    return strcpy(copy, text);
}

int layers_look(session_layers *layers, const char *capability, layers_offers *offers) {
    cJSON *told = signalled_json("offers.json");
    size_t count = (size_t)cJSON_GetArraySize(told);
    (void)layers;
    *offers = (layers_offers){count == 0 ? NULL : spisor_memory_allocate(count * sizeof(layers_offer)), 0};
    const cJSON *offer;
    cJSON_ArrayForEach(offer, told) {
        offers->list[offers->count++] = (layers_offer){copy_of(json_text(offer, "id")),
                                                       (layers_standing)member(offer, "standing")->valueint};
    }
    note(capability);
    note(" looked for\n");
    cJSON_Delete(told);
    return 1;
}

void layers_free_offers(layers_offers *offers) {
    for (size_t index = 0; index < offers->count; index++) {
        spisor_memory_release(offers->list[index].id);
    }
    spisor_memory_release(offers->list);
}

/** Notes variable, which `before` holds as earlier, NULL for not at all. */
static void add_noted(cJSON *noted, const cJSON *variable, const char *earlier, const cJSON *secrets) {
    cJSON *entry = cJSON_AddObjectToObject(noted, variable->string);
    if (holds_text(secrets, variable->string)) {
        return;
    }
    cJSON_AddStringToObject(entry, "set", variable->valuestring);
    if (earlier != NULL) {
        cJSON_AddStringToObject(entry, "before", earlier);
    }
}

int layers_add_note(spisor_program *program, cJSON *environment, const cJSON *users, const cJSON *secrets, cJSON **refusal) {
    cJSON *noted = cJSON_CreateObject();
    const cJSON *variable;
    (void)program;
    *refusal = NULL;
    remove_variable(environment, NOTE);
    (void)hold_while_signalled("layers.noting", NULL, NULL);
    cJSON_ArrayForEach(variable, environment) {
        const char *earlier = spisor_program_variable(users, variable->string);
        if (earlier == NULL || strcmp(earlier, variable->valuestring) != 0) {
            add_noted(noted, variable, earlier, secrets);
        }
    }
    char *text = cJSON_PrintUnformatted(noted);
    int is_added = text != NULL && cJSON_AddStringToObject(environment, NOTE, text) != NULL;
    cJSON_free(text);
    cJSON_Delete(noted);
    return is_added;
}

int layers_is_note(const char *name) {
    return strcmp(name, NOTE) == 0;
}

void layers_close(session_layers *layers) {
    if (layers == NULL) {
        return;
    }
    int had_time = hold_while_signalled("layers.leaving", is_stopped_leaving, (void *)layers->voice);
    note(had_time ? "closed\n" : "closed at once\n");
    spisor_value_release(&layers->config);
    spisor_value_release(&layers->access);
    cJSON_Delete(layers->door_json);
    spisor_memory_release(layers);
}

/** @implNote What this computer's own organization set is not the test's to read. */
managed_place managed_place_here(void) {
    static signal_path folder;
    folder = signal_named("managed");
    return (managed_place){folder.text, {NULL, NULL}, {NULL, NULL}};
}
