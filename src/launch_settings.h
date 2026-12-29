#ifndef LAUNCH_SETTINGS_H
#define LAUNCH_SETTINGS_H

#include "cJSON.h"
#include "program/layers.h"
#include "settings_sources.h"

/** What the user set that a launch goes by. */
typedef struct launch_settings {
    /** spisor's own settings as they hold for Claude Code. */
    cJSON *own;
    /** The model map in the front door's settings, NULL for none. */
    cJSON *map;
    /** The front door's setting for where it passes on what no provider answers, NULL for none. */
    char *upstream;
    /** What the user is to be told of the map: that it is lost, or that nobody can know. NULL for nothing. */
    char *doubt;
} launch_settings;

/**
 * Reads them from sources, by what door says of its settings: 1, or 0 with *refusal set, or with it NULL when memory runs out.
 * For launch_settings_end whatever comes back.
 */
int launch_settings_read(const settings_sources *sources, const runtime_layers_front_door *door, launch_settings *settings,
                         cJSON **refusal);

void launch_settings_end(launch_settings *settings);

#endif
