#include "login_method.h"

#include <string.h>

#include "claude.h"
#include "environment/other_service.h"
#include "environment/settings_layers.h"
#include "own_login.h"
#include "said.h"
#include "text.h"

#define SERVICE "service"
#define TOKEN "token"
#define KEY "key"
#define KEY_HELPER "keyHelper"
#define LOGIN_VARIABLE "loginToken"
#define KEPT_KEY "keptKey"
#define KEPT_KEY_SOURCE "/login managed key"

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

/** Adds the key Claude Code keeps itself. */
static int add_kept_key(cJSON *set, const cJSON *environment) {
    int is_out_of_memory = 0;
    if (!has_kept_key(environment, &is_out_of_memory)) {
        return !is_out_of_memory;
    }
    cJSON *kept = cJSON_CreateObject();
    return add_new_item(set, KEPT_KEY, whole_or_nothing(kept, kept != NULL && cJSON_AddTrueToObject(kept, "isKept") != NULL));
}

/** Adds what Claude Code goes by unless it is in bare mode: a login token, an account and the key it keeps. */
static int add_logins(cJSON *set, const claude_session *session, const cJSON *layers) {
    int is_out_of_memory = 0;
    int has_account = has_kept_account(session->environment, session->is_on_mac, &is_out_of_memory);
    return !is_out_of_memory && cJSON_AddBoolToObject(set, "hasAccount", has_account) != NULL &&
           add_variable_method(set, LOGIN_VARIABLE, CLAUDE_LOGIN_TOKEN_VARIABLE, session, layers) &&
           add_kept_key(set, session->environment);
}

cJSON *login_methods_set(const claude_session *session, const cJSON *layers, int has_own_login) {
    cJSON *set = cJSON_CreateObject();
    cJSON *settled = environment_with_logins_of(session->environment, layers);
    int is_bare = settled != NULL && is_bare_mode(session, settled);
    int is_whole = set != NULL && settled != NULL && cJSON_AddBoolToObject(set, "hasOwnLogin", has_own_login) != NULL &&
                   add_service(set, session, layers) && add_variable_method(set, TOKEN, CLAUDE_TOKEN_VARIABLE, session, layers) &&
                   add_variable_method(set, KEY, CLAUDE_KEY_VARIABLE, session, layers) && add_key_helper(set, layers, is_bare) &&
                   (is_bare || add_logins(set, session, layers));
    cJSON_Delete(settled);
    return whole_or_nothing(set, is_whole);
}

static login_method method_set(const cJSON *set, login_kind kind, const char *name) {
    return (login_method){kind, NULL, member(set, name)};
}

static login_method method_by_files(const cJSON *set) {
    static const struct {
        const char *name;
        login_kind kind;
    } ORDER[] = {{TOKEN, LOGIN_TOKEN}, {KEY_HELPER, LOGIN_KEY_HELPER}, {KEY, LOGIN_KEY}, {LOGIN_VARIABLE, LOGIN_CLAUDE}};
    if (member(set, SERVICE) != NULL) {
        return method_set(set, LOGIN_OTHER_SERVICE, SERVICE);
    }
    if (!cJSON_IsTrue(member(set, "hasOwnLogin"))) {
        return (login_method){LOGIN_NONE, NULL, NULL};
    }
    for (size_t index = 0; index < sizeof ORDER / sizeof *ORDER; index++) {
        if (member(set, ORDER[index].name) != NULL) {
            return method_set(set, ORDER[index].kind, ORDER[index].name);
        }
    }
    int is_kept_key = member(set, KEPT_KEY) != NULL && !cJSON_IsTrue(member(set, "hasAccount"));
    return is_kept_key ? method_set(set, LOGIN_KEY, KEPT_KEY) : (login_method){LOGIN_CLAUDE, NULL, NULL};
}

/** Whether a variable of the folder's settings decides, which Claude Code leaves out of its answer. */
static int is_left_out(const login_method *by_files) {
    return cJSON_IsTrue(member(by_files->setter, "isProjects")) && by_files->kind != LOGIN_KEY_HELPER;
}

static login_method key_method(const cJSON *set, const cJSON *answer) {
    const char *source = json_text(answer, "keySource");
    int is_kept = source == NULL ? member(set, KEY) == NULL : strcmp(source, KEPT_KEY_SOURCE) == 0;
    return method_set(set, LOGIN_KEY, is_kept ? KEPT_KEY : KEY);
}

/** Which of the two variables with a token it is; by its own name where neither is known to be set. */
static login_method token_method(const cJSON *set, const char *method) {
    if (member(set, TOKEN) != NULL) {
        return method_set(set, LOGIN_TOKEN, TOKEN);
    }
    return member(set, LOGIN_VARIABLE) != NULL ? method_set(set, LOGIN_CLAUDE, LOGIN_VARIABLE)
                                               : (login_method){LOGIN_UNKNOWN_METHOD, method, NULL};
}

static login_method method_by_answer(const cJSON *set, const cJSON *answer) {
    const char *method = json_text(answer, "method");
    if (!cJSON_IsTrue(member(answer, "isThere"))) {
        return (login_method){LOGIN_NONE, NULL, NULL};
    }
    if (method != NULL && strcmp(method, "claude.ai") == 0) {
        return (login_method){LOGIN_CLAUDE, NULL, NULL};
    }
    if (method != NULL && strcmp(method, "api_key") == 0) {
        return key_method(set, answer);
    }
    if (method != NULL && strcmp(method, "api_key_helper") == 0) {
        return method_set(set, LOGIN_KEY_HELPER, KEY_HELPER);
    }
    if (method != NULL && strcmp(method, "oauth_token") == 0) {
        return token_method(set, method);
    }
    if (method != NULL && strcmp(method, "third_party") == 0) {
        return (login_method){LOGIN_OTHER_SERVICE, json_text(answer, "provider"), member(set, SERVICE)};
    }
    return (login_method){LOGIN_UNKNOWN_METHOD, method, NULL};
}

login_method login_method_of(const cJSON *set, const cJSON *answer) {
    login_method by_files = method_by_files(set);
    if (answer == NULL) {
        return by_files;
    }
    login_method by_answer = method_by_answer(set, answer);
    return by_answer.kind != LOGIN_OTHER_SERVICE && is_left_out(&by_files) ? by_files : by_answer;
}
