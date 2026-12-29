#ifndef SETTINGS_SOURCES_H
#define SETTINGS_SOURCES_H

#include "cJSON.h"
#include "program/program.h"
#include "runtime/config.h"
#include "runtime/settings.h"

/**
 * What the settings of the user are read through, and whose they are: the folder of Claude Code's, and the one that goes with
 * the user from computer to computer.
 */
typedef struct settings_sources {
    const runtime_settings_definition *settings;
    const runtime_config_definition *config;
    char *home;
    char *portable;
} settings_sources;

/**
 * Finds those of program: 1, or 0 with *refusal set, or with it NULL when memory runs out. For settings_sources_end whatever
 * comes back.
 */
int settings_sources_find(spisor_program *program, settings_sources *sources, cJSON **refusal);

/** The folder that goes with the user, freed by the caller; 0 as settings_sources_find. */
int find_portable_folder(spisor_program *program, char **portable, cJSON **refusal);

void settings_sources_end(settings_sources *sources);

#endif
