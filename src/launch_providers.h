#ifndef LAUNCH_PROVIDERS_H
#define LAUNCH_PROVIDERS_H

#include "environment/providers.h"
#include "program/layers.h"

/** What the plugins offer that bring models of other vendors, in the name forebay gives it. */
#define PROVIDER_CAPABILITY "forebay.connector"

/** session_providers with the texts it holds. */
typedef struct launch_providers {
    session_providers now;
    char *awaited;
    char *not_installed;
    char *installed_since;
} launch_providers;

/** The providers of layers as they stand now, for launch_providers_end whatever comes back; 0 when memory runs out. */
int launch_providers_look(spisor_program_layers *layers, launch_providers *providers);

void launch_providers_end(launch_providers *providers);

#endif
