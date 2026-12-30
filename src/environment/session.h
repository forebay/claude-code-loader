#ifndef ENVIRONMENT_SESSION_H
#define ENVIRONMENT_SESSION_H

#include "cJSON.h"
#include "environment/address.h"
#include "environment/managed_settings.h"
#include "environment/providers.h"

/** What Claude Code's environment is made of, as one launch found it, all of it borrowed. */
typedef struct claude_session {
    /** The user's own, without what a launch around this one set. */
    const cJSON *environment;
    /** The folder Claude Code is started in, absolute. */
    const char *folder;
    /** What follows `cc`, which Claude Code is handed. */
    const char *const *arguments;
    size_t argument_count;
    /** claude_managed_place, but in a test. */
    managed_place managed;
    const char *loader_id;
    front_door door;
    /** Whether nothing serves as the front door, whatever its address was, and why, NULL when that is not known. */
    int is_door_missing;
    const char *why_door_is_missing;
    /** The front door's address as the user is told it. */
    const char *address;
    /** The front door's setting for where it passes on what no provider answers, its default included. */
    const char *upstream;
    /** The user's stored model map, NULL for none. */
    const cJSON *map;
    /** This loader's own settings. */
    const cJSON *settings;
    session_providers providers;
    /** The folder what is learned of the models is kept below. */
    const char *cache;
    int is_on_mac;
} claude_session;

#endif
