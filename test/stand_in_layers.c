#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "layers.h"

#include "environment/managed_settings.h"
#include "managed_here.h"
#include "cli/refusal.h"
#include "program/environment.h"
#include "spisor/allocation.h"
#include "stand_in_signals.h"
#include "text.h"

/**
 * @file
 * Layers in name only: the front door is what `door.json` says, the plugins are what `offers.json` says, `layers.opening`
 * `layers.noting` and `layers.leaving` hold them, and `layers.log` tells what they were asked for.
 */

#define LOG "layers.log"

struct session_layers {
    const layers_voice *voice;
    cJSON *door_json;
    layers_front_door door;
};

static void note(const char *line) {
    signal_path path = signal_named(LOG);
    (void)spisor_append_file(path.text, (const uint8_t *)line, strlen(line));
}

static int is_stopped_opening(void *context) {
    const layers_voice *voice = context;
    return voice->asks_to_stop(voice->context, LAYERS_OPENING);
}

static int is_stopped_leaving(void *context) {
    const layers_voice *voice = context;
    return voice->asks_to_stop(voice->context, LAYERS_LEAVING);
}

cJSON *layers_users_environment(const cJSON *environment) {
    cJSON *users = cJSON_Duplicate(environment, 1);
    cJSON_DeleteItemFromObjectCaseSensitive(users, "OF_THE_OUTER_LAUNCH");
    return users;
}

layers_outcome layers_open(spisor_program *program, const cJSON *environment, const layers_voice *voice, session_layers **layers,
                           cJSON **refusal) {
    static const char *const FAILED = "the layers do not form";
    (void)program;
    *layers = NULL;
    *refusal = NULL;
    note(spisor_program_variable(environment, "OF_THE_OUTER_LAUNCH") == NULL ? "open\n" : "open for an outer launch\n");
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
    *opened = (session_layers){voice, door,
                               {cJSON_IsTrue(member(door, "isMissing")), json_text(door, "whyMissing"), json_text(door, "address"),
                                json_text(door, "askedAddress"), json_text(door, "authorization"), json_text(door, "manifest")}};
    voice->say(voice->context, "a line of the layers");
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

int layers_add_note(cJSON *environment, const cJSON *before) {
    cJSON *names = cJSON_CreateArray();
    const cJSON *variable;
    (void)hold_while_signalled("layers.noting", NULL, NULL);
    cJSON_ArrayForEach(variable, environment) {
        if (member(before, variable->string) == NULL) {
            cJSON_AddItemToArray(names, cJSON_CreateString(variable->string));
        }
    }
    char *text = cJSON_PrintUnformatted(names);
    int is_added = text != NULL && cJSON_AddStringToObject(environment, "STAND_IN_NOTE", text) != NULL;
    cJSON_free(text);
    cJSON_Delete(names);
    return is_added;
}

void layers_close(session_layers *layers) {
    if (layers == NULL) {
        return;
    }
    int had_time = hold_while_signalled("layers.leaving", is_stopped_leaving, (void *)layers->voice);
    note(had_time ? "closed\n" : "closed at once\n");
    cJSON_Delete(layers->door_json);
    spisor_memory_release(layers);
}

/** @implNote What this computer's own organization set is not the test's to read. */
managed_place managed_place_here(void) {
    static signal_path folder;
    folder = signal_named("managed");
    return (managed_place){folder.text, {NULL, NULL}, {NULL, NULL}};
}
