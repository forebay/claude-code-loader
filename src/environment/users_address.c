#include "environment/users_address.h"

#include <string.h>

#include "address_text.h"
#include "claude.h"
#include "cli/refusal.h"
#include "environment/settings_files.h"
#include "front_door.h"
#include "program/environment.h"
#include "settings_file.h"
#include "spisor/allocation.h"
#include "system.h"
#include "text.h"

#define NOT_STARTED ", so nothing was started"
#define MOST_DESCRIPTION_PARTS 3

/**
 * Whether address is the front door of this session.
 *
 * @implNote By its port on this computer: nothing else can answer there, its secret may be that of a session before, and
 * another front door before this one may have been called `localhost`.
 */
static int is_front_door(const claude_session *session, const char *address) {
    return download_same_origin(address, session->address) || is_same_port_here(address, session->address);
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
    message[MOST_DESCRIPTION_PARTS + 1] = has_login ? ", which is not taken" NOT_STARTED : NOT_STARTED;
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
    instead[MOST_DESCRIPTION_PARTS] = " instead" NOT_STARTED;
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

static cJSON *file_refusal(const char *path, const char *const *described, int may_be_passed_on_to) {
    const char *message[MOST_DESCRIPTION_PARTS + 3] = {path, " sets " CLAUDE_ADDRESS_VARIABLE " to "};
    const char *fix[] = {"take " CLAUDE_ADDRESS_VARIABLE " out of the env in ", path,
                         may_be_passed_on_to ? ", and to go on using that address set " FRONT_DOOR_UPSTREAM " to it" : ""};
    memcpy(message + 2, described, MOST_DESCRIPTION_PARTS * sizeof *described);
    message[MOST_DESCRIPTION_PARTS + 2] = ", which " CLAUDE_LABEL " goes by and so past " FRONT_DOOR_PLUGIN NOT_STARTED;
    char *way_out = joined_text(fix, 3);
    cJSON *refusal = way_out == NULL ? NULL : cli_refusal(message, MOST_DESCRIPTION_PARTS + 3, way_out);
    spisor_memory_release(way_out);
    return refusal;
}

/** The refusal of a settings file at path that sets address, NULL when memory runs out. */
static cJSON *address_refusal(const claude_session *session, const char *path, const char *address) {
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
    return file_refusal(path, described, may_be_passed_on_to);
}

static cJSON *unreadable_refusal(const char *path) {
    const char *message[] = {path, " cannot be read, and " CLAUDE_LABEL " may still find an address in it and go past "
                             FRONT_DOOR_PLUGIN NOT_STARTED};
    const char *fix[] = {"make ", path, " a file you may read that holds plain JSON, without a comment, a comma after a last "
                         "item or a \\u0000, or remove it"};
    char *way_out = joined_text(fix, 3);
    cJSON *refusal = way_out == NULL ? NULL : cli_refusal(message, 2, way_out);
    spisor_memory_release(way_out);
    return refusal;
}

/** The address the `env` of settings names, borrowed; NULL for none. */
static const char *address_in(const cJSON *settings) {
    const char *address = NULL;
    const cJSON *setting;
    cJSON_ArrayForEach(setting, settings) {
        if (setting->string != NULL && strcmp(setting->string, CLAUDE_ENVIRONMENT_SETTING) == 0 && cJSON_IsObject(setting)) {
            address = spisor_program_variable(setting, CLAUDE_ADDRESS_VARIABLE);
        }
    }
    return address;
}

static int is_file_left_to_us(const claude_session *session, const char *path, cJSON **refusal) {
    settings_file_state state;
    cJSON *settings = read_settings_file(path, &state);
    const char *address = address_in(settings);
    if (state == SETTINGS_FILE_UNREADABLE) {
        *refusal = unreadable_refusal(path);
    } else if (address != NULL) {
        *refusal = address_refusal(session, path, address);
    }
    int is_left = state == SETTINGS_FILE_READ && address == NULL;
    cJSON_Delete(settings);
    return is_left;
}

int is_address_left_to_us(const claude_session *session, cJSON **refusal) {
    *refusal = NULL;
    if (!is_variable_left_to_us(session, refusal)) {
        return 0;
    }
    cJSON *files = claude_settings_files(session->environment, session->folder, !IS_WINDOWS);
    int is_left = files != NULL;
    const cJSON *path;
    cJSON_ArrayForEach(path, files) {
        is_left = is_left && is_file_left_to_us(session, path->valuestring, refusal);
    }
    cJSON_Delete(files);
    return is_left;
}
