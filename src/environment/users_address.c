#include "environment/users_address.h"

#include <string.h>

#include "address_text.h"
#include "claude.h"
#include "cli/refusal.h"
#include "download/origin.h"
#include "environment/settings_files.h"
#include "front_door.h"
#include "program/environment.h"
#include "settings_file.h"
#include "spisor/allocation.h"
#include "system.h"
#include "text.h"

/**
 * Whether address is the front door of this session.
 *
 * @implNote By its origin alone: nothing else can answer there, and its secret may be that of a session before.
 */
static int is_front_door(const claude_session *session, const char *address) {
    return download_same_origin(address, session->address);
}

static int is_passed_on_to(const claude_session *session, const char *address) {
    return session->upstream != NULL && is_same_address(address, session->upstream);
}

static cJSON *variable_refusal(const char *address, const char *upstream) {
    const char *message[] = {CLAUDE_ADDRESS_VARIABLE " is set to ", address, ", and " CLAUDE_LABEL
                             " would send what you sign in with there to ", upstream, " instead, so nothing was started"};
    const char *fix[] = {"set " FRONT_DOOR_UPSTREAM " to ", address, ", or unset " CLAUDE_ADDRESS_VARIABLE};
    char *ways_out = joined_text(fix, 3);
    cJSON *refusal = ways_out == NULL ? NULL : cli_refusal(message, 5, ways_out);
    spisor_memory_release(ways_out);
    return refusal;
}

static int is_variable_left_to_us(const claude_session *session, cJSON **refusal) {
    const char *address = filled_text(spisor_program_variable(session->environment, CLAUDE_ADDRESS_VARIABLE));
    if (address == NULL || is_front_door(session, address) || is_passed_on_to(session, address)) {
        return 1;
    }
    char *shown = shown_address(address);
    char *upstream = shown_address(session->upstream == NULL ? "another address" : session->upstream);
    *refusal = shown == NULL || upstream == NULL ? NULL : variable_refusal(shown, upstream);
    spisor_memory_release(upstream);
    spisor_memory_release(shown);
    return 0;
}

static cJSON *file_refusal(const char *path, const char *address) {
    int is_empty = address[0] == '\0';
    const char *message[] = {path, " sets " CLAUDE_ADDRESS_VARIABLE " to ", is_empty ? "nothing" : address,
                             ", which " CLAUDE_LABEL " goes by and so past " FRONT_DOOR_PLUGIN ", so nothing was started"};
    const char *fix[] = {"take " CLAUDE_ADDRESS_VARIABLE " out of the env in ", path,
                         is_empty ? "" : ", and to go on using that address set " FRONT_DOOR_UPSTREAM " to it"};
    char *way_out = joined_text(fix, 3);
    cJSON *refusal = way_out == NULL ? NULL : cli_refusal(message, 4, way_out);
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

static int is_file_left_to_us(const char *path, cJSON **refusal) {
    int is_out_of_memory = 0;
    cJSON *settings = read_settings_file(path, &is_out_of_memory);
    const char *address = address_in(settings);
    int is_left = address == NULL && !is_out_of_memory;
    char *shown = address == NULL ? NULL : address[0] == '\0' ? spisor_memory_duplicate_text("") : shown_address(address);
    *refusal = shown == NULL ? NULL : file_refusal(path, shown);
    spisor_memory_release(shown);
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
        is_left = is_left && is_file_left_to_us(path->valuestring, refusal);
    }
    cJSON_Delete(files);
    return is_left;
}
