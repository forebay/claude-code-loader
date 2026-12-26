#include "environment/no_front_door.h"

#include "claude.h"
#include "cli/refusal.h"
#include "front_door.h"

#define START_AGAIN "close every " CLAUDE_LABEL " window and start again"
#define NOTHING_STARTED ", so nothing was started"

int has_front_door(const claude_session *session) {
    return !session->is_door_missing && session->address != NULL && session->door.asked_address != NULL;
}

static cJSON *missing_refusal(const char *why) {
    const char *parts[4] = {FRONT_DOOR_PLUGIN ", which " CLAUDE_LABEL " is reached through, is not running",
                            why == NULL ? "" : ": ", why == NULL ? "" : why, NOTHING_STARTED};
    return cli_refusal(parts, 4, START_AGAIN);
}

cJSON *no_front_door_refusal(const claude_session *session) {
    static const char *const WITHOUT_PORT =
        FRONT_DOOR_PLUGIN " runs and declares no port " CLAUDE_LABEL " could reach it at" NOTHING_STARTED;
    static const char *const WITHOUT_SECRET =
        FRONT_DOOR_PLUGIN " asks for the secret of this session, which cannot be read" NOTHING_STARTED;
    if (session->is_door_missing) {
        return missing_refusal(session->why_door_is_missing);
    }
    return session->address == NULL ? cli_refusal(&WITHOUT_PORT, 1, "install a version of " FRONT_DOOR_PLUGIN " that declares one")
                                    : cli_refusal(&WITHOUT_SECRET, 1, START_AGAIN);
}
