#include "environment/other_service.h"

#include "claude.h"
#include "cli/refusal.h"
#include "environment/layer_refusal.h"
#include "environment/settings_layers.h"
#include "front_door.h"
#include "nothing_started.h"
#include "program/environment.h"
#include "text.h"

#define EFFECT ", with which " CLAUDE_LABEL " asks another service, past " FRONT_DOOR_PLUGIN

/** The variable of variables that has Claude Code ask another service; NULL for none. */
static const char *other_service(const cJSON *variables) {
    static const char *const SWITCHES[] = CLAUDE_OTHER_SERVICES;
    for (size_t index = 0; index < sizeof SWITCHES / sizeof *SWITCHES; index++) {
        if (is_switched_on(spisor_program_variable(variables, SWITCHES[index]))) {
            return SWITCHES[index];
        }
    }
    return filled_text(spisor_program_variable(variables, CLAUDE_SOCKET_VARIABLE)) == NULL ? NULL : CLAUDE_SOCKET_VARIABLE;
}

static cJSON *variable_refusal(const char *name) {
    const char *message[] = {name, " is set" EFFECT NOTHING_STARTED};
    const char *fix[] = {"unset ", name, ", or start " CLAUDE_LABEL " with `" CLAUDE_BINARY "`"};
    return refusal_with_fix(message, sizeof message / sizeof *message, fix, sizeof fix / sizeof *fix);
}

const char *other_service_set(const cJSON *environment, const cJSON *layers, const cJSON **setter) {
    const char *name = other_service(environment);
    const cJSON *layer;
    *setter = NULL;
    cJSON_ArrayForEach(layer, layers) {
        if (name == NULL && may_count(layer)) {
            name = other_service(member(layer, "env"));
            *setter = name == NULL ? NULL : layer;
        }
    }
    return name;
}

int is_service_left_to_us(const claude_session *session, const cJSON *layers, cJSON **refusal) {
    const cJSON *setter;
    const char *name = other_service_set(session->environment, layers, &setter);
    *refusal = NULL;
    if (name != NULL) {
        *refusal = setter == NULL ? variable_refusal(name) : detour_refusal(setter, &(detour){name, EFFECT, "take ", " out of "});
    }
    return name == NULL;
}
