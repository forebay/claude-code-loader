#include "environment/uncounted_settings.h"

#include "claude.h"
#include "environment/lines.h"
#include "environment/own_proxy.h"
#include "environment/settings_layers.h"
#include "environment/variable_names.h"
#include "text.h"
#include "handed_address.h"
#include "told_lines.h"

#define DOORS_TOKEN "the front door's token"
#define USERS_ENVIRONMENT "your environment"

/** Adds what layer, NULL for the user's environment, sets under name. */
static int add_uncounted(cJSON *uncounted, const char *name, const cJSON *layer, const char *instead) {
    cJSON *entry = cJSON_CreateObject();
    int is_managed = layer != NULL && is_managed_layer(layer);
    const char *file = layer == NULL ? USERS_ENVIRONMENT : is_managed ? "your organization's settings" : json_text(layer, "name");
    if (entry != NULL && cJSON_AddStringToObject(entry, "name", name) != NULL &&
        cJSON_AddStringToObject(entry, "file", file) != NULL && cJSON_AddStringToObject(entry, "instead", instead) != NULL &&
        cJSON_AddBoolToObject(entry, "isManaged", is_managed) != NULL && cJSON_AddItemToArray(uncounted, entry)) {
        return 1;
    }
    cJSON_Delete(entry);
    return 0;
}

/** Whether variable chooses a login Claude Code does not go by once it is handed the placeholder. */
static int is_other_login(const cJSON *variable) {
    static const char *const LOGINS[] = CLAUDE_OTHER_LOGINS;
    int is_login = 0;
    for (size_t index = 0; index < sizeof LOGINS / sizeof *LOGINS; index++) {
        is_login = is_login || is_variable(variable->string, LOGINS[index]);
    }
    return is_login && !is_blank(cJSON_GetStringValue(variable));
}

static int add_other_logins(cJSON *uncounted, const cJSON *environment) {
    int are_added = 1;
    const cJSON *variable;
    cJSON_ArrayForEach(variable, environment) {
        are_added = are_added && (!is_other_login(variable) || add_uncounted(uncounted, variable->string, NULL, DOORS_TOKEN));
    }
    return are_added;
}

/** Adds the models an organization sets, which Claude Code leaves to the program that says it decides. */
static int add_managed_models(cJSON *uncounted, const cJSON *layer) {
    int are_added = 1;
    const cJSON *name;
    cJSON_ArrayForEach(name, member(layer, "modelSettings")) {
        are_added = are_added && add_uncounted(uncounted, name->valuestring, layer, "the models cc starts with");
    }
    return are_added;
}

/** Whether the user names a proxy where a project's is not taken. */
static int has_own_proxy(const cJSON *environment, const cJSON *layers) {
    int is_named = names_proxy(environment);
    const cJSON *layer;
    cJSON_ArrayForEach(layer, layers) {
        is_named = is_named || (!is_passed_over(layer) && !is_repositorys_layer(layer) && names_proxy(member(layer, "env")));
    }
    return is_named;
}

/** What holds in place of variable, which layer sets; NULL when it counts. */
static const char *holding_instead(const cJSON *variable, const cJSON *layer, int is_placeholder, int is_proxied) {
    int is_untaken = is_placeholder && is_repositorys_layer(layer);
    if (is_variable(variable->string, TOLD_LINES_VARIABLE) || is_variable(variable->string, HANDED_ADDRESS_VARIABLE) ||
        is_variable(variable->string, CLAUDE_HOST_VARIABLE)) {
        return "what cc sets itself";
    }
    if (is_placeholder && (is_variable(variable->string, CLAUDE_TOKEN_VARIABLE) || is_other_login(variable))) {
        return DOORS_TOKEN;
    }
    if (is_untaken && is_proxy_variable(variable->string) && filled_text(variable->valuestring) != NULL) {
        return is_proxied ? "the proxy you set yourself" : "no proxy";
    }
    return is_untaken && is_proxied && is_proxy_exceptions(variable->string) ? "the exceptions you set yourself" : NULL;
}

cJSON *uncounted_by(const settled_start *start, const cJSON *environment, const cJSON *layers) {
    cJSON *uncounted = cJSON_CreateArray();
    int are_added = uncounted != NULL && (!start->is_placeholder || add_other_logins(uncounted, environment));
    int is_proxied = has_own_proxy(environment, layers);
    const cJSON *layer;
    cJSON_ArrayForEach(layer, layers) {
        const cJSON *variables = is_passed_over(layer) ? NULL : member(layer, "env");
        const cJSON *variable;
        if (start->is_placeholder && is_managed_layer(layer) && !is_passed_over(layer)) {
            are_added = are_added && add_managed_models(uncounted, layer);
        }
        cJSON_ArrayForEach(variable, variables) {
            const char *instead = holding_instead(variable, layer, start->is_placeholder, is_proxied);
            are_added = are_added && (instead == NULL || add_uncounted(uncounted, variable->string, layer, instead));
        }
    }
    if (!are_added) {
        cJSON_Delete(uncounted);
        return NULL;
    }
    return uncounted;
}

cJSON *uncounted_settings(const claude_session *session, const cJSON *layers, cJSON **refusal) {
    settled_start start;
    cJSON *ignored = cJSON_CreateArray();
    *refusal = NULL;
    if (ignored == NULL) {
        return NULL;
    }
    int may_start = settled_start_init(&start, session, layers, ignored, refusal);
    cJSON *uncounted = may_start ? uncounted_by(&start, session->environment, layers) : NULL;
    settled_start_end(&start);
    cJSON_Delete(ignored);
    return uncounted;
}

int tell_uncounted(const cJSON *uncounted, cJSON *lines) {
    int are_told = uncounted != NULL;
    const cJSON *entry;
    cJSON_ArrayForEach(entry, uncounted) {
        const char *line[] = {json_text(entry, "name"), " in ", json_text(entry, "file"), " does not count in cc, what holds instead: ",
                              json_text(entry, "instead")};
        are_told = are_told && add_line(lines, line, sizeof line / sizeof *line);
    }
    return are_told;
}
