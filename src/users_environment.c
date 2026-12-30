#include "users_environment.h"

#include <string.h>

#include "claude.h"
#include "cli/refusal.h"
#include "current_folder.h"
#include "environment/layer_refusal.h"
#include "environment/lines.h"
#include "environment/own_header.h"
#include "environment/own_proxy.h"
#include "environment/settings_layers.h"
#include "environment/variable_names.h"
#include "handed_address.h"
#include "loader_id.h"
#include "nothing_started.h"
#include "own_login.h"
#include "program/environment.h"
#include "spisor/allocation.h"
#include "text.h"

#define AROUND "the " LOADER_COMMAND " around this one"
#define RUN_OUTSIDE "run it in a window outside this session"
#define UNREAD_CONSEQUENCE                                                                                                    \
    ", and a key or a token in it may be for your " CLAUDE_ADDRESS_VARIABLE ", which " AROUND " replaced" NOTHING_STARTED

static const char *const LOGINS[] = {CLAUDE_KEY_VARIABLE, CLAUDE_TOKEN_VARIABLE};

static int is_kept(const cJSON *kept, const char *name) {
    const cJSON *held;
    cJSON_ArrayForEach(held, kept) {
        if (is_variable(held->valuestring, name)) {
            return 1;
        }
    }
    return 0;
}

/** Whether a key or a token is there, and each that is there is the user's own. */
static int is_login_known(const users_variables *users) {
    int is_known = 0;
    for (size_t index = 0; index < sizeof LOGINS / sizeof *LOGINS; index++) {
        const char *login = spisor_program_variable(users->found.variables, LOGINS[index]);
        if (login != NULL && *login != '\0') {
            if (is_kept(users->found.kept, LOGINS[index])) {
                return 0;
            }
            is_known = 1;
        }
    }
    return is_known;
}

/** Takes out the address with all that was meant for it. */
static void lose_address(users_variables *users) {
    static const char *const MEANT_FOR_IT[] = {CLAUDE_ADDRESS_VARIABLE, CLAUDE_KEY_VARIABLE, CLAUDE_TOKEN_VARIABLE, CLAUDE_HEADERS_VARIABLE};
    users->is_address_lost = 1;
    users->is_login_left_out = 1;
    for (size_t index = 0; index < sizeof MEANT_FOR_IT / sizeof *MEANT_FOR_IT; index++) {
        forget_variable(users->found.variables, MEANT_FOR_IT[index]);
    }
}

/** Puts the user's address in place of the front door's where they have a login for it, or loses it; 0 when memory runs out. */
static int put_address_back(users_variables *users) {
    char *address = NULL;
    if (is_login_known(users) && !find_told_upstream(users->found.variables, &address)) {
        return 0;
    }
    if (address == NULL) {
        lose_address(users);
    }
    int is_put = address == NULL || spisor_program_set_variable(users->found.variables, CLAUDE_ADDRESS_VARIABLE, address);
    spisor_memory_release(address);
    return is_put;
}

spisor_program_layers_launch own_launch(const cJSON *environment) {
    return (spisor_program_layers_launch){LOADER_ID, LOADER_COMMAND, environment, 0};
}

static int find_users(spisor_program *program, const cJSON *environment, users_variables *users, cJSON **refusal) {
    spisor_program_layers_launch launch = own_launch(environment);
    *users = (users_variables){{NULL, NULL, 0}, 0, 0};
    return spisor_program_find_users_environment(program, &launch, &users->found, refusal);
}

/** Whether the launch around this one put the front door's address in environment in place of one of the user's, who set none since. */
static int is_address_replaced(const cJSON *environment, const users_variables *users) {
    const char *address = spisor_program_variable(environment, CLAUDE_ADDRESS_VARIABLE);
    const char *handed = spisor_program_variable(environment, HANDED_ADDRESS_VARIABLE);
    return is_kept(users->found.kept, CLAUDE_ADDRESS_VARIABLE) && address != NULL && handed != NULL && strcmp(address, handed) == 0;
}

int users_environment(spisor_program *program, const cJSON *environment, users_variables *users, cJSON **refusal) {
    return find_users(program, environment, users, refusal) &&
           (!is_address_replaced(environment, users) || put_address_back(users)) && forget_upstream(users->found.variables);
}

/** Takes out the key and the token the launch around this one set. */
static void forget_handed_login(users_variables *users) {
    users->is_login_left_out = 1;
    for (size_t index = 0; index < sizeof LOGINS / sizeof *LOGINS; index++) {
        if (is_kept(users->found.kept, LOGINS[index])) {
            forget_variable(users->found.variables, LOGINS[index]);
        }
    }
}

static cJSON *login_without_address_refusal(const cJSON *layer) {
    const char *message[] = {AROUND " replaced your " CLAUDE_ADDRESS_VARIABLE " and nobody here knows it any more, and what ",
                             json_text(layer, "name"), " has " CLAUDE_LABEL " sign in with there could go to Anthropic", NOTHING_STARTED};
    return cli_refusal(message, sizeof message / sizeof *message, RUN_OUTSIDE);
}

/** Sets *has_login to whether the settings hold a login for the user's address, refused where that is not known; 0 as users_environment. */
static int find_login_of_settings(const claude_session *session, int is_address_known, int *has_login, cJSON **refusal) {
    cJSON *layers = claude_settings_layers(session, refusal);
    if (layers == NULL) {
        *refusal = *refusal == NULL ? NULL : refusal_with_consequence(*refusal, UNREAD_CONSEQUENCE, ", or " RUN_OUTSIDE);
        return 0;
    }
    const cJSON *layer = login_layer(layers);
    int may_start = layer == NULL || is_address_known || is_address_settled(layers);
    *refusal = may_start ? NULL : login_without_address_refusal(layer);
    *has_login = layer != NULL && is_address_known;
    cJSON_Delete(layers);
    return may_start;
}

/** Whether the user has a login of any kind, the settings asked last, in which *is_known is 0 as users_environment. */
static int has_any_login(const claude_session *session, int is_address_known, int *is_known, cJSON **refusal) {
    int is_out_of_memory = 0;
    int has_login = is_address_known && has_own_login(session->environment, "", session->is_on_mac, &is_out_of_memory);
    *is_known = !is_out_of_memory && (has_login || find_login_of_settings(session, is_address_known, &has_login, refusal));
    return has_login;
}

/** put_address_back for a command nobody stands before, which sends each login of the user's by itself; 0 as users_environment. */
static int settle_address(const claude_session *session, users_variables *users, cJSON **refusal) {
    char *address = NULL;
    char *folder = current_folder(refusal);
    claude_session as_the_user = *session;
    as_the_user.environment = users->found.variables;
    as_the_user.folder = folder;
    forget_handed_login(users);
    int is_settled = 0;
    if (folder != NULL && find_told_upstream(users->found.variables, &address)) {
        int has_login = has_any_login(&as_the_user, address != NULL, &is_settled, refusal);
        if (is_settled && !has_login) {
            lose_address(users);
        }
        is_settled = is_settled &&
                     (!has_login || spisor_program_set_variable(users->found.variables, CLAUDE_ADDRESS_VARIABLE, address));
    }
    spisor_memory_release(address);
    spisor_memory_release(folder);
    return is_settled;
}

int users_environment_past_door(spisor_program *program, const claude_session *session, users_variables *users, cJSON **refusal) {
    return find_users(program, session->environment, users, refusal) &&
           (!is_address_replaced(session->environment, users) || settle_address(session, users, refusal)) &&
           forget_upstream(users->found.variables);
}

void users_environment_end(users_variables *users) {
    spisor_program_free_users_environment(&users->found);
}

/** Whether what a launch puts under name, or finds there, may be a secret. */
static int may_hold_secret(const char *name) {
    static const char *const SECRETS[] = {CLAUDE_KEY_VARIABLE, CLAUDE_TOKEN_VARIABLE, CLAUDE_LOGIN_TOKEN_VARIABLE, CLAUDE_HEADERS_VARIABLE};
    int is_secret = is_proxy_variable(name);
    for (size_t index = 0; index < sizeof SECRETS / sizeof *SECRETS; index++) {
        is_secret = is_secret || is_variable(name, SECRETS[index]);
    }
    return is_secret;
}

static int add_secrets_of(const cJSON *variables, cJSON *secrets) {
    const cJSON *variable;
    cJSON_ArrayForEach(variable, variables) {
        if (may_hold_secret(variable->string) && !add_text_to(secrets, variable->string)) {
            return 0;
        }
    }
    return 1;
}

int add_note_without_secrets(spisor_program *program, cJSON *environment, const users_variables *users, cJSON **refusal) {
    const cJSON *variables = users->found.variables;
    spisor_program_layers_launch launch = own_launch(environment);
    int had_address = users->is_address_lost || spisor_program_variable(variables, CLAUDE_ADDRESS_VARIABLE) != NULL;
    const char *handed = spisor_program_variable(environment, CLAUDE_ADDRESS_VARIABLE);
    int is_handed = !had_address || handed == NULL || spisor_program_set_variable(environment, HANDED_ADDRESS_VARIABLE, handed);
    cJSON *secrets = cJSON_CreateArray();
    *refusal = NULL;
    int is_added = is_handed && secrets != NULL && add_secrets_of(environment, secrets) && add_secrets_of(variables, secrets) &&
                   (!had_address || add_text_to(secrets, CLAUDE_ADDRESS_VARIABLE)) &&
                   spisor_program_add_launch_note(program, &launch, environment, variables, secrets, refusal);
    cJSON_Delete(secrets);
    return is_added;
}

/** Whether name, which a launch around this one changed, has the user do without what they had: given says what is handed on. */
static int is_left_changed(const users_variables *users, const cJSON *given, int is_token_ours, const char *name) {
    const char *before = spisor_program_variable(users->found.variables, name);
    const char *after = spisor_program_variable(given, name);
    int is_left_out = users->is_login_left_out && (is_variable(name, CLAUDE_KEY_VARIABLE) || is_variable(name, CLAUDE_TOKEN_VARIABLE));
    int is_same = before == NULL || after == NULL ? before == after : strcmp(before, after) == 0;
    return is_same && !is_left_out && !is_variable(name, CLAUDE_ADDRESS_VARIABLE) && !is_variable(name, CLAUDE_HEADERS_VARIABLE) &&
           !(is_token_ours && is_variable(name, CLAUDE_TOKEN_VARIABLE));
}

/** The names left changed, joined, "" for none; NULL when memory runs out. */
static char *changed_names(const users_variables *users, const cJSON *given, int is_token_ours) {
    char *names = spisor_memory_duplicate_text("");
    const cJSON *name;
    cJSON_ArrayForEach(name, users->found.kept) {
        if (names != NULL && is_left_changed(users, given, is_token_ours, name->valuestring)) {
            const char *parts[3] = {names, *names == '\0' ? "" : ", ", name->valuestring};
            char *longer = spisor_joined_text(parts, 3);
            spisor_memory_release(names);
            names = longer;
        }
    }
    return names;
}

/** Adds the line that tells of names and of an address that is lost, of at least one; 0 when memory runs out. */
static int add_changed(const char *names, int is_address_lost, cJSON *lines) {
    int has_names = *names != '\0';
    const char *parts[] = {AROUND " changed what you had and noted only the names, since a secret may be in it; this " LOADER_COMMAND " ",
                           has_names ? "goes by what that one left in " : "", names, has_names && is_address_lost ? " and " : "",
                           is_address_lost ? "does not use your " CLAUDE_ADDRESS_VARIABLE ", nor a key, a token or headers you had for it: "
                                             "for these, " RUN_OUTSIDE : ""};
    return add_line(lines, parts, sizeof parts / sizeof *parts);
}

int tell_users_environment(const users_variables *users, const cJSON *given, int is_token_ours, cJSON *lines) {
    static const char *const UNREADABLE = "what " AROUND " changed in your variables cannot be read, so each stays as it is now";
    if (users->found.is_note_unreadable) {
        return add_line(lines, &UNREADABLE, 1);
    }
    char *names = changed_names(users, given, is_token_ours);
    int is_told = names != NULL && ((*names == '\0' && !users->is_address_lost) || add_changed(names, users->is_address_lost, lines));
    spisor_memory_release(names);
    return is_told;
}
