#include "environment/own_environment.h"

#include "address_text.h"
#include "claude.h"
#include "download/origin.h"
#include "program/environment.h"
#include "system.h"

/** Takes the variable called name out, in any case of its letters where the system finds it so. */
static void remove_variable(cJSON *environment, const char *name) {
    while (spisor_program_variable(environment, name) != NULL) {
        if (IS_WINDOWS) {
            cJSON_DeleteItemFromObject(environment, name);
        } else {
            cJSON_DeleteItemFromObjectCaseSensitive(environment, name);
        }
    }
}

/** @implNote The front door may have answered at another port when the `cc` around this one was started. */
static int is_handed_address(const char *address, const front_door *door, int is_token_handed) {
    return address != NULL && ((is_token_handed && download_is_loopback_url(address)) ||
                               download_same_origin(address, door->asked_address) ||
                               is_same_port_here(address, door->asked_address));
}

cJSON *users_own_environment(const cJSON *environment, const front_door *door) {
    cJSON *own = cJSON_Duplicate(environment, 1);
    int is_token_handed = is_handed_placeholder(environment, door);
    if (own != NULL && is_handed_address(spisor_program_variable(own, CLAUDE_ADDRESS_VARIABLE), door, is_token_handed)) {
        remove_variable(own, CLAUDE_ADDRESS_VARIABLE);
    }
    if (own != NULL && is_token_handed) {
        remove_variable(own, CLAUDE_TOKEN_VARIABLE);
    }
    return own;
}
