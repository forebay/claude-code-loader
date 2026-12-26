#ifndef FOLDER_NAMES_H
#define FOLDER_NAMES_H

#include "cJSON.h"

typedef enum folder_names_state { FOLDER_NAMES_READ, FOLDER_NAMES_UNREADABLE, FOLDER_NAMES_OUT_OF_MEMORY } folder_names_state;

/** The names of what lies in the folder at path, sorted, none for one that is not there; freed. NULL with *state set. */
cJSON *folder_names(const char *path, folder_names_state *state);

#endif
