#include "environment/settled_start.h"

#include "environment/emptied_token.h"
#include "environment/gateway_sign_in.h"
#include "environment/other_service.h"
#include "environment/own_header.h"
#include "environment/own_proxy.h"
#include "environment/settings_layers.h"
#include "environment/users_address.h"

static int is_door_known(const claude_session *session) {
    return session->door.asked_address != NULL && session->door.authorization != NULL;
}

/** Settles whom Claude Code signs in as, and whether that is left to it. */
static int settle_login(settled_start *start, const claude_session *session, const cJSON *layers, cJSON *lines, cJSON **refusal) {
    settled_logins logins = {start->variables, has_key_helper(layers, start->is_bare), start->is_bare};
    start->through = environment_through(session->environment, &logins, &session->door, session->is_on_mac, refusal);
    start->is_placeholder = start->through != NULL && is_handed_placeholder(start->through, &session->door);
    return start->through != NULL && is_token_or_login_left(layers, start->is_placeholder, start->is_bare, lines, refusal) &&
           (start->is_placeholder || is_header_left_to_us(layers, refusal));
}

int settled_start_init(settled_start *start, const claude_session *session, const cJSON *layers, cJSON *lines, cJSON **refusal) {
    *refusal = NULL;
    *start = (settled_start){NULL, 0, NULL, 0};
    if (!is_address_left_to_us(session, layers, refusal) || !is_service_left_to_us(session, layers, refusal) ||
        !is_gateway_unasked(layers, refusal) || !is_proxy_passed_by(session, layers, refusal)) {
        return 0;
    }
    start->variables = environment_with_logins_of(session->environment, layers);
    if (start->variables == NULL) {
        return 0;
    }
    start->is_bare = is_bare_mode(session, start->variables);
    return !is_door_known(session) || settle_login(start, session, layers, lines, refusal);
}

void settled_start_end(settled_start *start) {
    cJSON_Delete(start->through);
    cJSON_Delete(start->variables);
}
