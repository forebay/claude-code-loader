#include "environment/users_address.h"

#include <string.h>

#include "address_text.h"
#include "claude.h"
#include "cli/refusal.h"
#include "environment/layer_refusal.h"
#include "environment/settings_layers.h"
#include "front_door.h"
#include "nothing_started.h"
#include "program/environment.h"
#include "spisor/allocation.h"
#include "text.h"

#define MOST_DESCRIPTION_PARTS 3

/**
 * Whether address is the front door of this session.
 *
 * @implNote By its port on this computer: nothing else can answer there, its secret may be that of a session before, and
 * another front door before this one may have been called `localhost`.
 */
static int is_front_door(const claude_session *session, const char *address) {
    return session->address != NULL &&
           (download_same_origin(address, session->address) || is_same_port_here(address, session->address));
}

static int is_passed_on_to(const claude_session *session, const char *address) {
    return session->upstream != NULL && is_same_address(address, session->upstream);
}

/** Has parts, of MOST_DESCRIPTION_PARTS, tell address, borrowing from it. */
static void describe(const read_address *address, const char **parts) {
    int is_readable = address->kind != ADDRESS_UNREADABLE;
    parts[0] = is_readable ? address->origin : "an address that cannot be read";
    parts[1] = address->has_path ? " and a path" : "";
    parts[2] = address->kind == ADDRESS_WITH_LOGIN ? ", with a name and password in it" : "";
}

static cJSON *untaken_refusal(const read_address *address) {
    const char *message[MOST_DESCRIPTION_PARTS + 2] = {CLAUDE_ADDRESS_VARIABLE " is set to "};
    int has_login = address->kind == ADDRESS_WITH_LOGIN;
    describe(address, message + 1);
    message[MOST_DESCRIPTION_PARTS + 1] = has_login ? ", which is not taken" NOTHING_STARTED : NOTHING_STARTED;
    return cli_refusal(message, MOST_DESCRIPTION_PARTS + 2,
                       has_login ? "take the name and password out of " CLAUDE_ADDRESS_VARIABLE ", or unset it"
                                 : "set " CLAUDE_ADDRESS_VARIABLE
                                   " to an address that begins with http:// or https:// and has no space, or unset it");
}

/** The refusal of address, whose token would go to upstream, which is on the same host with is_same_host. */
static cJSON *foreign_refusal(const read_address *address, const read_address *upstream, int is_same_host) {
    const char *message[2 * MOST_DESCRIPTION_PARTS + 3] = {CLAUDE_ADDRESS_VARIABLE " is set to "};
    const char **instead = message + MOST_DESCRIPTION_PARTS + 2;
    describe(address, message + 1);
    message[MOST_DESCRIPTION_PARTS + 1] = ", and " CLAUDE_LABEL " would send what you sign in with there to ";
    describe(upstream, instead);
    if (is_same_host || upstream->kind != ADDRESS_WHOLE) {
        instead[0] = is_same_host ? "another path there" : "another address";
        instead[1] = instead[2] = "";
    }
    instead[MOST_DESCRIPTION_PARTS] = " instead" NOTHING_STARTED;
    return cli_refusal(message, 2 * MOST_DESCRIPTION_PARTS + 3,
                       "set " FRONT_DOOR_UPSTREAM " to the same address, or unset " CLAUDE_ADDRESS_VARIABLE);
}

static int is_variable_left_to_us(const claude_session *session, cJSON **refusal) {
    const char *text = filled_text(spisor_program_variable(session->environment, CLAUDE_ADDRESS_VARIABLE));
    const char *upstream_text = session->upstream == NULL ? "" : session->upstream;
    read_address address;
    read_address upstream;
    if (text == NULL || is_front_door(session, text) || is_passed_on_to(session, text)) {
        return 1;
    }
    if (address_read(text, &address) && address_read(upstream_text, &upstream)) {
        *refusal = address.kind == ADDRESS_WHOLE
                       ? foreign_refusal(&address, &upstream, download_same_origin(text, upstream_text))
                       : untaken_refusal(&address);
    }
    return 0;
}

static cJSON *layer_refusal(const char *name, const char *const *described, int may_be_passed_on_to) {
    const char *message[MOST_DESCRIPTION_PARTS + 3] = {name, " sets " CLAUDE_ADDRESS_VARIABLE " to "};
    const char *fix[] = {"take " CLAUDE_ADDRESS_VARIABLE " out of the env in ", name,
                         may_be_passed_on_to ? ", and to go on using that address set " FRONT_DOOR_UPSTREAM " to it" : ""};
    memcpy(message + 2, described, MOST_DESCRIPTION_PARTS * sizeof *described);
    message[MOST_DESCRIPTION_PARTS + 2] = ", which " CLAUDE_LABEL " goes by and so past " FRONT_DOOR_PLUGIN NOTHING_STARTED;
    char *way_out = spisor_joined_text(fix, 3);
    cJSON *refusal = way_out == NULL ? NULL : cli_refusal(message, MOST_DESCRIPTION_PARTS + 3, way_out);
    spisor_memory_release(way_out);
    return refusal;
}

/** The refusal of the settings called name that set address, NULL when memory runs out. */
static cJSON *address_refusal(const claude_session *session, const char *name, const char *address) {
    const char *described[MOST_DESCRIPTION_PARTS] = {"nothing", "", ""};
    read_address read;
    if (!address_read(address, &read)) {
        return NULL;
    }
    if (address[0] != '\0') {
        describe(&read, described);
    }
    int may_be_passed_on_to =
        read.kind == ADDRESS_WHOLE && !is_front_door(session, address) && !is_passed_on_to(session, address);
    return layer_refusal(name, described, may_be_passed_on_to);
}

static cJSON *managed_address_refusal(void) {
    const char *message = "Your organization sets the address " CLAUDE_LABEL " uses, so " MANAGED_END;
    return managed_refusal(&message, 1, MANAGED_WAY_OUT);
}

/** The refusal of address in a `--settings` that may be none, a word of the prompt with is_behind; NULL when memory runs out. */
static cJSON *doubtful_refusal(const char *address, int is_behind) {
    const char *message[MOST_DESCRIPTION_PARTS + 2] = {
        is_behind ? "a " CLAUDE_SETTINGS_ARGUMENT " behind -- sets " CLAUDE_ADDRESS_VARIABLE " to "
                  : "a " CLAUDE_SETTINGS_ARGUMENT " beside an option cc does not know sets " CLAUDE_ADDRESS_VARIABLE " to "};
    read_address read;
    if (!address_read(address, &read)) {
        return NULL;
    }
    describe(&read, message + 1);
    message[MOST_DESCRIPTION_PARTS + 1] =
        is_behind ? ", and whether " CLAUDE_LABEL " goes by it or takes it for a word of the prompt cannot be told" NOTHING_STARTED
                  : ", and whether " CLAUDE_LABEL " goes by it cannot be told" NOTHING_STARTED;
    return cli_refusal(message, MOST_DESCRIPTION_PARTS + 2,
                       is_behind ? "put " CLAUDE_SETTINGS_ARGUMENT " before -- and take " CLAUDE_ADDRESS_VARIABLE
                                   " out of it, or leave it out of the prompt"
                                 : "take " CLAUDE_ADDRESS_VARIABLE " out of every " CLAUDE_SETTINGS_ARGUMENT
                                   ", or leave the option cc does not know out");
}

static int is_layer_left_to_us(const claude_session *session, const cJSON *layer, cJSON **refusal) {
    const char *address = spisor_program_variable(member(layer, "env"), CLAUDE_ADDRESS_VARIABLE);
    if (address == NULL || (is_passed_over(layer) && !is_doubtful_layer(layer))) {
        return 1;
    }
    *refusal = is_managed_layer(layer)    ? managed_address_refusal()
               : is_doubtful_layer(layer) ? doubtful_refusal(address, is_behind_options(layer))
                                          : address_refusal(session, json_text(layer, "name"), address);
    return 0;
}

int is_address_left_to_us(const claude_session *session, const cJSON *layers, cJSON **refusal) {
    *refusal = NULL;
    int is_left = session->address == NULL || is_variable_left_to_us(session, refusal);
    const cJSON *layer;
    cJSON_ArrayForEach(layer, layers) {
        is_left = is_left && is_layer_left_to_us(session, layer, refusal);
    }
    return is_left;
}
