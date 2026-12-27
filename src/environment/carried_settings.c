#include "environment/carried_settings.h"

#include "claude.h"
#include "environment/own_proxy.h"
#include "environment/settings_layers.h"
#include "environment/variable_names.h"
#include "program/environment.h"
#include "text.h"

static int is_of_the_models(const char *name) {
    static const char *const PREFIXES[] = CLAUDE_MODEL_PREFIXES;
    for (size_t index = 0; index < sizeof PREFIXES / sizeof *PREFIXES; index++) {
        if (is_variable_with(name, PREFIXES[index])) {
            return 1;
        }
    }
    return 0;
}

static int is_carried(const cJSON *layer, const char *name, int is_host_ours) {
    int is_users = !is_host_ours || !is_repositorys_layer(layer);
    return is_of_the_models(name) || (is_proxy_exceptions(name) && is_users) || (is_proxy_variable(name) && is_users && is_host_ours);
}

int carry_settings(cJSON *environment, const cJSON *layers, int is_host_ours) {
    int are_carried = 1;
    const cJSON *layer;
    cJSON_ArrayForEach(layer, layers) {
        const cJSON *variables = is_passed_over(layer) ? NULL : member(layer, "env");
        const cJSON *variable;
        cJSON_ArrayForEach(variable, variables) {
            are_carried = are_carried && (!is_carried(layer, variable->string, is_host_ours) ||
                                          spisor_program_set_variable(environment, variable->string, variable->valuestring));
        }
    }
    return are_carried;
}

const cJSON *layer_with_untaken_proxy(const cJSON *layers) {
    const cJSON *layer;
    cJSON_ArrayForEach(layer, layers) {
        if (is_repositorys_layer(layer) && names_proxy(member(layer, "env"))) {
            return layer;
        }
    }
    return NULL;
}
