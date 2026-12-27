#include "login_method.h"

#include <string.h>

#include "claude.h"
#include "environment/other_service.h"
#include "environment/settings_layers.h"
#include "own_login.h"
#include "program/environment.h"
#include "said.h"
#include "text.h"

#define SERVICE "service"
#define TOKEN "token"
#define KEY "key"
#define KEY_HELPER "keyHelper"

/** Adds under name what sets a method: variable, NULL for a setting, in layer, NULL for the environment. */
static int add_method(cJSON *set, const char *name, const char *variable, const cJSON *layer) {
    cJSON *setter = cJSON_CreateObject();
    int is_projects = layer != NULL && is_repositorys_layer(layer);
    int is_whole = setter != NULL && add_setter(setter, variable, layer) &&
                   cJSON_AddBoolToObject(setter, "isProjects", is_projects) != NULL;
    return add_new_item(set, name, whole_or_nothing(setter, is_whole));
}

static int add_variable_method(cJSON *set, const char *name, const char *variable, const claude_session *session,
                               const cJSON *layers) {
    const cJSON *layer;
    const char *value = variable_in_force(session->environment, layers, variable, &layer);
    return is_blank(value) || add_method(set, name, variable, layer);
}

static int add_service(cJSON *set, const claude_session *session, const cJSON *layers) {
    const cJSON *layer;
    const char *variable = other_service_set(session->environment, layers, &layer);
    return variable == NULL || add_method(set, SERVICE, variable, layer);
}

static int add_key_helper(cJSON *set, const cJSON *layers, int is_bare) {
    const cJSON *layer = key_helper_layer(layers, is_bare);
    return layer == NULL || add_method(set, KEY_HELPER, NULL, layer);
}

/** Adds the key Claude Code keeps itself, where no variable holds one. */
static int add_kept_key(cJSON *set, const cJSON *environment) {
    int is_out_of_memory = 0;
    if (member(set, KEY) != NULL || !has_kept_key(environment, &is_out_of_memory)) {
        return !is_out_of_memory;
    }
    cJSON *kept = cJSON_CreateObject();
    return add_new_item(set, KEY, whole_or_nothing(kept, kept != NULL && cJSON_AddTrueToObject(kept, "isKept") != NULL));
}

cJSON *login_methods_set(const claude_session *session, const cJSON *layers, int has_own_login) {
    cJSON *set = cJSON_CreateObject();
    cJSON *settled = environment_with_logins_of(session->environment, layers);
    int is_bare = settled != NULL && is_bare_mode(session, settled);
    int has_login_token = settled != NULL && !is_bare && !is_blank(spisor_program_variable(settled, CLAUDE_LOGIN_TOKEN_VARIABLE));
    int is_whole = set != NULL && settled != NULL && cJSON_AddBoolToObject(set, "hasOwnLogin", has_own_login) != NULL &&
                   cJSON_AddBoolToObject(set, "hasLoginToken", has_login_token) != NULL && add_service(set, session, layers) &&
                   add_variable_method(set, TOKEN, CLAUDE_TOKEN_VARIABLE, session, layers) &&
                   add_variable_method(set, KEY, CLAUDE_KEY_VARIABLE, session, layers) && add_key_helper(set, layers, is_bare) &&
                   (is_bare || add_kept_key(set, session->environment));
    cJSON_Delete(settled);
    return whole_or_nothing(set, is_whole);
}

static login_method method_set(const cJSON *set, login_kind kind, const char *name) {
    return (login_method){kind, NULL, member(set, name)};
}

static login_method method_by_files(const cJSON *set) {
    const cJSON *key = member(set, KEY);
    int is_key_behind = cJSON_IsTrue(member(key, "isKept"));
    if (member(set, SERVICE) != NULL) {
        return method_set(set, LOGIN_OTHER_SERVICE, SERVICE);
    }
    if (!cJSON_IsTrue(member(set, "hasOwnLogin"))) {
        return (login_method){LOGIN_NONE, NULL, NULL};
    }
    if (member(set, TOKEN) != NULL) {
        return method_set(set, LOGIN_TOKEN, TOKEN);
    }
    if (key != NULL && !is_key_behind) {
        return method_set(set, LOGIN_KEY, KEY);
    }
    if (member(set, KEY_HELPER) != NULL) {
        return method_set(set, LOGIN_KEY_HELPER, KEY_HELPER);
    }
    return key != NULL && !cJSON_IsTrue(member(set, "hasLoginToken")) ? method_set(set, LOGIN_KEY, KEY)
                                                                     : (login_method){LOGIN_CLAUDE, NULL, NULL};
}

login_method login_method_of(const cJSON *set, const cJSON *answer) {
    static const struct {
        const char *method;
        login_kind kind;
        const char *name;
    } METHODS[] = {{"claude.ai", LOGIN_CLAUDE, NULL},
                   {"api_key", LOGIN_KEY, KEY},
                   {"api_key_helper", LOGIN_KEY_HELPER, KEY_HELPER}};
    const char *method = json_text(answer, "method");
    if (answer == NULL) {
        return method_by_files(set);
    }
    if (!cJSON_IsTrue(member(answer, "isThere"))) {
        return (login_method){LOGIN_NONE, NULL, NULL};
    }
    for (size_t index = 0; method != NULL && index < sizeof METHODS / sizeof *METHODS; index++) {
        if (strcmp(METHODS[index].method, method) == 0) {
            const char *name = METHODS[index].name;
            return (login_method){METHODS[index].kind, NULL, name == NULL ? NULL : member(set, name)};
        }
    }
    if (method != NULL && strcmp(method, "oauth_token") == 0) {
        return member(set, TOKEN) != NULL ? method_set(set, LOGIN_TOKEN, TOKEN) : (login_method){LOGIN_CLAUDE, NULL, NULL};
    }
    if (method != NULL && strcmp(method, "third_party") == 0) {
        return (login_method){LOGIN_OTHER_SERVICE, json_text(answer, "provider"), member(set, SERVICE)};
    }
    return (login_method){LOGIN_UNKNOWN_METHOD, method, NULL};
}
