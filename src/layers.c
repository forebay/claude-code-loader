#include "layers.h"

#include <string.h>

#include "environment/variable_names.h"
#include "loader_id.h"
#include "program/environment.h"
#include "program/service_refusal.h"
#include "runtime/layers.h"
#include "settings_sources.h"
#include "spisor/allocation.h"
#include "text.h"

#define SERVICE "layers.0"
#define SERVICE_REVISION 1
/** What the service names when it cannot read the note of a launch around this one. */
#define NOTE_VARIABLE "SPISOR_LAUNCH"

struct session_layers {
    const runtime_layers_definition *service;
    const layers_voice *voice;
    runtime_layers_open_answer opened;
    layers_front_door door;
};

static const runtime_layers_definition *find_service(spisor_program *program, cJSON **refusal) {
    *refusal = NULL;
    return spisor_program_service(program, SERVICE, SERVICE_REVISION, refusal);
}

/** Why service declined with status, for the user; it releases why. */
static cJSON *refusal_of(const runtime_layers_definition *service, spisor_status status, spisor_refusal *why) {
    cJSON *refusal = spisor_program_service_refusal(LOADER_COMMAND, status, why);
    service->release_refusal(service->context, why);
    return refusal;
}

static cJSON *variables_of(const runtime_variable *variables, size_t count) {
    cJSON *environment = cJSON_CreateObject();
    for (size_t index = 0; environment != NULL && index < count; index++) {
        if (cJSON_AddStringToObject(environment, variables[index].name, variables[index].value) == NULL) {
            cJSON_Delete(environment);
            return NULL;
        }
    }
    return environment;
}

/** Has users hold what the service answered; 0 when memory runs out. */
static int take_answer(const runtime_layers_environment_answer *answer, layers_environment *users) {
    users->variables = variables_of(answer->variables, answer->variable_count);
    users->kept = cJSON_CreateArray();
    int is_taken = users->variables != NULL && users->kept != NULL;
    for (size_t index = 0; is_taken && index < answer->kept_count; index++) {
        int is_note = strcmp(answer->kept[index], NOTE_VARIABLE) == 0;
        users->is_note_unreadable |= is_note;
        is_taken = is_note || add_text_to(users->kept, answer->kept[index]);
    }
    return is_taken;
}

int layers_users_environment(spisor_program *program, const cJSON *environment, layers_environment *users, cJSON **refusal) {
    const runtime_layers_definition *service = find_service(program, refusal);
    runtime_layers_note_argument argument = SPISOR_INIT(runtime_layers_note_argument);
    runtime_layers_environment_answer answer = SPISOR_INIT(runtime_layers_environment_answer);
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    *users = (layers_environment){NULL, NULL, 0};
    if (service == NULL) {
        return 0;
    }
    runtime_variable *given = spisor_program_variables(environment, &argument.given_count);
    argument.loader = LOADER_ID;
    argument.given = given;
    spisor_status status = given == NULL ? SPISOR_OUT_OF_MEMORY
                                         : service->users_environment(service->context, &argument, &answer, &why);
    int is_known = status == SPISOR_OK && take_answer(&answer, users);
    *refusal = refusal_of(service, status == SPISOR_OK ? SPISOR_OUT_OF_MEMORY : status, &why);
    service->release_environment_answer(service->context, &answer);
    spisor_memory_release(given);
    return is_known;
}

void layers_free_environment(layers_environment *environment) {
    cJSON_Delete(environment->variables);
    cJSON_Delete(environment->kept);
    *environment = (layers_environment){NULL, NULL, 0};
}

/** @implNote A voice that lost a line has said it, so there is nothing for the service to act on. */
static spisor_status say_line(void *context, const char *line, const char *fix, uint32_t is_passing) {
    const layers_voice *voice = context;
    voice->say(voice->context, line, fix, is_passing != 0);
    return SPISOR_OK;
}

static spisor_status end_wait_when_asked(void *context, uint32_t wait) {
    const layers_voice *voice = context;
    layers_moment moment = wait == RUNTIME_LAYERS_WAIT_LEAVING ? LAYERS_LEAVING : LAYERS_OPENING;
    return voice->asks_to_stop(voice->context, moment) ? SPISOR_REFUSED : SPISOR_OK;
}

static spisor_status open_for(const runtime_layers_definition *service, spisor_program *program, const cJSON *environment,
                              const char *portable, session_layers *layers, spisor_refusal *why) {
    runtime_layers_caller caller = {sizeof caller, (void *)layers->voice, say_line, end_wait_when_asked};
    runtime_layers_open_argument argument = SPISOR_INIT(runtime_layers_open_argument);
    runtime_variable *variables = spisor_program_variables(environment, &argument.environment_count);
    argument.loader = LOADER_ID;
    argument.version = spisor_program_version(program);
    argument.portable = portable;
    argument.state = spisor_program_state(program);
    argument.cache = spisor_program_cache(program);
    argument.environment = variables;
    spisor_status status = variables == NULL ? SPISOR_OUT_OF_MEMORY
                                             : service->open(service->context, &argument, &caller, &layers->opened, why);
    spisor_memory_release(variables);
    return status;
}

static layers_front_door door_of(const runtime_layers_front_door *found) {
    return (layers_front_door){.is_missing = found->is_missing != 0,
                               .why_missing = found->why_missing,
                               .address = found->address,
                               .asked_address = found->asked_address,
                               .authorization = found->authorization,
                               .config = found->config,
                               .access = found->access};
}

static void free_layers(session_layers *layers) {
    layers->service->release_open_answer(layers->service->context, &layers->opened);
    spisor_memory_release(layers);
}

static session_layers *layers_for(const runtime_layers_definition *service, const layers_voice *voice) {
    session_layers *layers = spisor_memory_allocate_zeroed(1, sizeof *layers);
    if (layers != NULL) {
        layers->service = service;
        layers->voice = voice;
        layers->opened.size = sizeof layers->opened;
    }
    return layers;
}

layers_outcome layers_open(spisor_program *program, const cJSON *environment, const layers_voice *voice, session_layers **layers,
                           cJSON **refusal) {
    char *portable = NULL;
    const runtime_layers_definition *service = find_service(program, refusal);
    *layers = NULL;
    if (service == NULL || !find_portable_folder(program, &portable, refusal)) {
        return LAYERS_FAILED;
    }
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    session_layers *formed = layers_for(service, voice);
    spisor_status status = formed == NULL ? SPISOR_OUT_OF_MEMORY : open_for(service, program, environment, portable, formed, &why);
    spisor_memory_release(portable);
    if (status == SPISOR_OK && !formed->opened.is_stopped) {
        formed->door = door_of(&formed->opened.front_door);
        *layers = formed;
        return LAYERS_FORMED;
    }
    *refusal = status == SPISOR_OK ? NULL : refusal_of(service, status, &why);
    if (formed != NULL) {
        free_layers(formed);
    }
    return status == SPISOR_OK ? LAYERS_STOPPED : LAYERS_FAILED;
}

const layers_front_door *layers_door(const session_layers *layers) {
    return &layers->door;
}

void layers_hold_for(session_layers *layers, double pid) {
    const runtime_layers_definition *service = layers->service;
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    spisor_status status = service->hold_for(service->context, layers->opened.session, (int64_t)pid, &why);
    if (status != SPISOR_OK && why.detail != NULL) {
        layers->voice->say(layers->voice->context, why.detail, why.fix, 0);
    }
    service->release_refusal(service->context, &why);
}

static int may_offer(const runtime_layers_plugin *plugin, const char *capability) {
    for (size_t index = 0; index < plugin->offer_count; index++) {
        if (strcmp(plugin->offers[index], capability) == 0) {
            return 1;
        }
    }
    return !plugin->is_known;
}

static layers_standing standing_of(uint32_t standing) {
    switch (standing) {
    case RUNTIME_LAYERS_SERVES:
        return LAYERS_SERVES;
    case RUNTIME_LAYERS_AWAITED:
        return LAYERS_AWAITED;
    case RUNTIME_LAYERS_NOT_INSTALLED:
        return LAYERS_NOT_INSTALLED;
    case RUNTIME_LAYERS_INSTALLED_SINCE:
        return LAYERS_INSTALLED_SINCE;
    default:
        return LAYERS_STAYS_AWAY;
    }
}

/** Has offers hold what looked tells of capability; 0 when memory runs out. */
static int take_offers(const runtime_layers_look_answer *looked, const char *capability, layers_offers *offers) {
    offers->list = spisor_memory_allocate_zeroed(looked->plugin_count + 1, sizeof *offers->list);
    for (size_t index = 0; offers->list != NULL && index < looked->plugin_count; index++) {
        const runtime_layers_plugin *plugin = &looked->plugins[index];
        if (!may_offer(plugin, capability)) {
            continue;
        }
        layers_offer *offer = &offers->list[offers->count];
        *offer = (layers_offer){spisor_memory_duplicate_text(plugin->id), standing_of(plugin->standing)};
        if (offer->id == NULL) {
            return 0;
        }
        offers->count++;
    }
    return offers->list != NULL;
}

int layers_look(session_layers *layers, const char *capability, layers_offers *offers) {
    const runtime_layers_definition *service = layers->service;
    runtime_layers_look_answer looked = SPISOR_INIT(runtime_layers_look_answer);
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    *offers = (layers_offers){NULL, 0};
    int is_known = service->look(service->context, layers->opened.session, &looked, &why) == SPISOR_OK &&
                   take_offers(&looked, capability, offers);
    service->release_look_answer(service->context, &looked);
    service->release_refusal(service->context, &why);
    return is_known;
}

void layers_free_offers(layers_offers *offers) {
    for (size_t index = 0; index < offers->count; index++) {
        spisor_memory_release(offers->list[index].id);
    }
    spisor_memory_release(offers->list);
    *offers = (layers_offers){NULL, 0};
}

/** The texts of names, borrowed, their list freed by the caller; NULL when memory runs out. */
static const char **texts_of(const cJSON *names, size_t *count) {
    const char **texts = spisor_memory_allocate_zeroed((size_t)cJSON_GetArraySize(names) + 1, sizeof *texts);
    const cJSON *name;
    *count = 0;
    cJSON_ArrayForEach(name, names) {
        if (texts != NULL) {
            texts[(*count)++] = name->valuestring;
        }
    }
    return texts;
}

int layers_is_note(const char *name) {
    return is_variable(name, NOTE_VARIABLE);
}

/** Has environment hold the note of noted, or none where that has none; 0 when memory runs out. */
static int take_note(const runtime_layers_environment_answer *noted, cJSON *environment) {
    for (size_t index = 0; index < noted->variable_count; index++) {
        const runtime_variable *variable = &noted->variables[index];
        if (layers_is_note(variable->name)) {
            return spisor_program_set_variable(environment, variable->name, variable->value);
        }
    }
    forget_variable(environment, NOTE_VARIABLE);
    return 1;
}

int layers_add_note(spisor_program *program, cJSON *environment, const cJSON *users, const cJSON *secrets, cJSON **refusal) {
    const runtime_layers_definition *service = find_service(program, refusal);
    runtime_layers_note_argument argument = SPISOR_INIT(runtime_layers_note_argument);
    runtime_layers_environment_answer noted = SPISOR_INIT(runtime_layers_environment_answer);
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    if (service == NULL) {
        return 0;
    }
    runtime_variable *given = spisor_program_variables(environment, &argument.given_count);
    runtime_variable *before = spisor_program_variables(users, &argument.users_count);
    const char **names = texts_of(secrets, &argument.secret_count);
    argument.loader = LOADER_ID;
    argument.given = given;
    argument.users = before;
    argument.secrets = names;
    spisor_status status = given == NULL || before == NULL || names == NULL
                               ? SPISOR_OUT_OF_MEMORY
                               : service->add_note(service->context, &argument, &noted, &why);
    int is_added = status == SPISOR_OK && take_note(&noted, environment);
    *refusal = refusal_of(service, status == SPISOR_OK ? SPISOR_OUT_OF_MEMORY : status, &why);
    service->release_environment_answer(service->context, &noted);
    spisor_memory_release((void *)names);
    spisor_memory_release(before);
    spisor_memory_release(given);
    return is_added;
}

/** @implNote Closing says OUT_OF_MEMORY while a hold may be left, and is then to be asked again. */
void layers_close(session_layers *layers) {
    if (layers == NULL) {
        return;
    }
    const runtime_layers_definition *service = layers->service;
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    if (service->close(service->context, layers->opened.session, &why) == SPISOR_OUT_OF_MEMORY) {
        service->release_refusal(service->context, &why);
        (void)service->close(service->context, layers->opened.session, &why);
    }
    service->release_refusal(service->context, &why);
    service->release_session(service->context, layers->opened.session);
    free_layers(layers);
}
