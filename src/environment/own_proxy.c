#include "environment/own_proxy.h"

#include <string.h>

#include "claude.h"
#include "environment/layer_refusal.h"
#include "environment/settings_layers.h"
#include "environment/variable_names.h"
#include "front_door.h"
#include "program/environment.h"
#include "spisor/allocation.h"
#include "text.h"

#define EXCEPTIONS "NO_PROXY"
#define EXCEPTIONS_IN_LOWER_CASE "no_proxy"
#define EVERY_HOST "*"
#define SEPARATORS ", \t"
#define EFFECT " without " FRONT_DOOR_HOST ", so that " CLAUDE_LABEL " asks your proxy for " FRONT_DOOR_PLUGIN

static int is_text(const char *text, size_t length, const char *expected) {
    return strlen(expected) == length && strncmp(text, expected, length) == 0;
}

/** Whether exceptions, NULL for none, leave this computer to be reached without a proxy. */
static int is_excepted(const char *exceptions) {
    const char *entry = exceptions == NULL ? "" : exceptions + strspn(exceptions, SEPARATORS);
    int is_every_host = strcmp(entry, EVERY_HOST) == 0;
    while (*entry != '\0') {
        size_t length = strcspn(entry, SEPARATORS);
        if (is_text(entry, length, FRONT_DOOR_HOST)) {
            return 1;
        }
        entry += length;
        entry += strspn(entry, SEPARATORS);
    }
    return is_every_host;
}

static const char *const PROXIES[] = {"HTTPS_PROXY", "https_proxy", "HTTP_PROXY", "http_proxy", "ALL_PROXY", "all_proxy"};
#define PROXY_COUNT (sizeof PROXIES / sizeof *PROXIES)

int is_proxy_variable(const char *name) {
    for (size_t index = 0; index < PROXY_COUNT; index++) {
        if (is_variable(name, PROXIES[index])) {
            return 1;
        }
    }
    return 0;
}

int is_proxy_exceptions(const char *name) {
    return is_variable(name, EXCEPTIONS) || is_variable(name, EXCEPTIONS_IN_LOWER_CASE);
}

int names_proxy(const cJSON *variables) {
    for (size_t index = 0; index < PROXY_COUNT; index++) {
        if (filled_text(spisor_program_variable(variables, PROXIES[index])) != NULL) {
            return 1;
        }
    }
    return 0;
}

/** Whether environment with layers over it has a proxy under name, one that only may count taking none away. */
static int is_proxy_under(const char *name, const cJSON *environment, const cJSON *layers) {
    int is_named = filled_text(spisor_program_variable(environment, name)) != NULL;
    const cJSON *layer;
    cJSON_ArrayForEach(layer, layers) {
        const char *proxy = may_count(layer) ? spisor_program_variable(member(layer, "env"), name) : NULL;
        is_named = proxy == NULL ? is_named : filled_text(proxy) != NULL || (is_named && is_doubtful_layer(layer));
    }
    return is_named;
}

static int is_proxy_named(const cJSON *environment, const cJSON *layers) {
    for (size_t index = 0; index < PROXY_COUNT; index++) {
        if (is_proxy_under(PROXIES[index], environment, layers)) {
            return 1;
        }
    }
    return 0;
}

/** The name under which variables hold exceptions that leave this computer out; NULL for none. */
static const char *lacking_exceptions(const cJSON *variables) {
    static const char *const NAMES[] = {EXCEPTIONS, EXCEPTIONS_IN_LOWER_CASE};
    for (size_t index = 0; index < sizeof NAMES / sizeof *NAMES; index++) {
        const char *exceptions = spisor_program_variable(variables, NAMES[index]);
        if (exceptions != NULL && !is_excepted(exceptions)) {
            return NAMES[index];
        }
    }
    return NULL;
}

int is_proxy_passed_by(const claude_session *session, const cJSON *layers, cJSON **refusal) {
    const cJSON *layer;
    *refusal = NULL;
    if (!is_proxy_named(session->environment, layers)) {
        return 1;
    }
    cJSON_ArrayForEach(layer, layers) {
        const char *name = may_outrank_ours(layer) ? lacking_exceptions(member(layer, "env")) : NULL;
        if (name != NULL) {
            *refusal = detour_refusal(layer, &(detour){name, EFFECT, "add " FRONT_DOOR_HOST " to ", " in "});
            return 0;
        }
    }
    return 1;
}

/** Sets name of environment to exceptions, NULL for none, with this computer among them. */
static int except_here(cJSON *environment, const char *name, const char *exceptions) {
    const char *parts[] = {exceptions, ",", FRONT_DOOR_HOST};
    if (is_excepted(exceptions)) {
        return spisor_program_set_variable(environment, name, exceptions);
    }
    if (is_blank(exceptions)) {
        return spisor_program_set_variable(environment, name, FRONT_DOOR_HOST);
    }
    char *whole = spisor_joined_text(parts, sizeof parts / sizeof *parts);
    int is_set = whole != NULL && spisor_program_set_variable(environment, name, whole);
    spisor_memory_release(whole);
    return is_set;
}

static char *exceptions_of(const cJSON *environment, const char *name, const char *other_name) {
    const char *exceptions = filled_text(spisor_program_variable(environment, name));
    const char *found = exceptions != NULL ? exceptions : spisor_program_variable(environment, other_name);
    return spisor_memory_duplicate_text(found == NULL ? "" : found);
}

int pass_proxy_by(cJSON *environment) {
    char *exceptions = exceptions_of(environment, EXCEPTIONS, EXCEPTIONS_IN_LOWER_CASE);
    char *in_lower_case = exceptions_of(environment, EXCEPTIONS_IN_LOWER_CASE, EXCEPTIONS);
    int is_passed_by = exceptions != NULL && in_lower_case != NULL && except_here(environment, EXCEPTIONS, exceptions) &&
                       except_here(environment, EXCEPTIONS_IN_LOWER_CASE, in_lower_case);
    spisor_memory_release(in_lower_case);
    spisor_memory_release(exceptions);
    return is_passed_by;
}
