#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "program/layers.h"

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

struct spisor_program_layers {
    runtime_layers_caller caller;
    cJSON *door_json;
    spisor_value_tree config;
    spisor_value_tree access;
    runtime_layers_front_door door;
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
    const runtime_layers_caller *caller = context;
    return caller->asks_to_stop(caller->context, RUNTIME_LAYERS_WAIT_OPENING) == SPISOR_REFUSED;
}

static int is_stopped_leaving(void *context) {
    const runtime_layers_caller *caller = context;
    return caller->asks_to_stop(caller->context, RUNTIME_LAYERS_WAIT_LEAVING) == SPISOR_REFUSED;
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

int spisor_program_find_users_environment(spisor_program *program, const spisor_program_layers_launch *launch,
                                          spisor_program_users_environment *users, cJSON **refusal) {
    const char *text = spisor_program_variable(launch->environment, NOTE);
    cJSON *note_of_outer = text == NULL ? NULL : cJSON_Parse(text);
    const cJSON *noted;
    (void)program;
    *refusal = NULL;
    *users = (spisor_program_users_environment){cJSON_Duplicate(launch->environment, 1), cJSON_CreateArray(),
                                                text != NULL && note_of_outer == NULL};
    cJSON_ArrayForEach(noted, note_of_outer) {
        take_back(users->variables, noted);
        if (noted->child == NULL) {
            (void)add_text_to(users->kept, noted->string);
        }
    }
    cJSON_Delete(note_of_outer);
    return 1;
}

void spisor_program_free_users_environment(spisor_program_users_environment *users) {
    cJSON_Delete(users->variables);
    cJSON_Delete(users->kept);
}

/** What door says of its settings under name, in tree; NULL for nothing. */
static const spisor_value *described(const cJSON *door, const char *name, spisor_value_tree *tree) {
    const cJSON *said = member(door, name);
    *tree = (spisor_value_tree)SPISOR_INIT(spisor_value_tree);
    return said != NULL && spisor_value_of_json(said, tree) == SPISOR_OK ? &tree->root : NULL;
}

spisor_program_layers_outcome spisor_program_layers_open(spisor_program *program,
                                                         const spisor_program_layers_launch *launch,
                                                         const runtime_layers_caller *caller,
                                                         spisor_program_layers **layers, cJSON **refusal) {
    static const char *const FAILED = "the layers do not form";
    (void)program, (void)launch;
    *layers = NULL;
    *refusal = NULL;
    note("open\n");
    if (!hold_while_signalled("layers.opening", is_stopped_opening, (void *)caller)) {
        note("stopped\n");
        return SPISOR_PROGRAM_LAYERS_STOPPED;
    }
    if (is_signalled("layers.fail")) {
        *refusal = cli_refusal(&FAILED, 1, "try again");
        return SPISOR_PROGRAM_LAYERS_FAILED;
    }
    spisor_program_layers *opened = spisor_memory_allocate(sizeof *opened);
    cJSON *door = signalled_json("door.json");
    opened->caller = *caller;
    opened->door_json = door;
    opened->door = (runtime_layers_front_door){.is_missing = (uint32_t)cJSON_IsTrue(member(door, "isMissing")),
                                       .why_missing = json_text(door, "whyMissing"),
                                       .address = json_text(door, "address"),
                                       .asked_address = json_text(door, "askedAddress"),
                                       .authorization = json_text(door, "authorization"),
                                       .config = described(door, "config", &opened->config),
                                       .access = described(door, "access", &opened->access)};
    caller->say(caller->context, "a line of the layers", "what to do about it", 0);
    caller->say(caller->context, "a line that passes", NULL, 1);
    *layers = opened;
    return SPISOR_PROGRAM_LAYERS_FORMED;
}

const runtime_layers_front_door *spisor_program_layers_door(const spisor_program_layers *layers) {
    return &layers->door;
}

void spisor_program_layers_hold_for(spisor_program_layers *layers, int64_t pid) {
    char line[64];
    (void)layers;
    snprintf(line, sizeof line, "held for %lld\n", (long long)pid);
    note(line);
}

static char *copy_of(const char *text) {
    char *copy = spisor_memory_allocate(strlen(text) + 1);
    return strcpy(copy, text);
}

int spisor_program_layers_look(spisor_program_layers *layers, runtime_layers_look_answer *looked) {
    cJSON *told = signalled_json("offers.json");
    size_t count = (size_t)cJSON_GetArraySize(told);
    runtime_layers_plugin *plugins = spisor_memory_allocate_zeroed(count + 1, sizeof *plugins);
    (void)layers;
    *looked = (runtime_layers_look_answer)SPISOR_INIT(runtime_layers_look_answer);
    looked->plugins = plugins;
    const cJSON *offer;
    cJSON_ArrayForEach(offer, told) {
        plugins[looked->plugin_count++] = (runtime_layers_plugin){.id = copy_of(json_text(offer, "id")),
                                                                  .standing = (uint32_t)member(offer, "standing")->valueint};
    }
    note("looked at\n");
    cJSON_Delete(told);
    return 1;
}

void spisor_program_layers_release_look(spisor_program_layers *layers, runtime_layers_look_answer *looked) {
    (void)layers;
    for (size_t index = 0; index < looked->plugin_count; index++) {
        spisor_memory_release((char *)looked->plugins[index].id);
    }
    spisor_memory_release((runtime_layers_plugin *)looked->plugins);
}

int spisor_program_layers_may_offer(const runtime_layers_plugin *plugin, const char *capability) {
    (void)plugin;
    return strcmp(capability, "forebay.connector") == 0;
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

int spisor_program_add_launch_note(spisor_program *program, const spisor_program_layers_launch *launch, cJSON *environment,
                                   const cJSON *users, const cJSON *secrets, cJSON **refusal) {
    cJSON *noted = cJSON_CreateObject();
    const cJSON *variable;
    (void)program, (void)launch;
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

int spisor_program_is_launch_note(const char *name) {
    return strcmp(name, NOTE) == 0;
}

void spisor_program_layers_close(spisor_program_layers *layers) {
    if (layers == NULL) {
        return;
    }
    int had_time = hold_while_signalled("layers.leaving", is_stopped_leaving, &layers->caller);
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
