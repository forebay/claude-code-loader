#ifndef FOLDER_NAMES_H
#define FOLDER_NAMES_H

#include "cJSON.h"

typedef enum folder_names_state { FOLDER_NAMES_READ, FOLDER_NAMES_UNREADABLE, FOLDER_NAMES_OUT_OF_MEMORY } folder_names_state;

/** The names of what lies in the folder at path, sorted, none for one that is not there; freed. NULL with *state set. */
cJSON *folder_names(const char *path, folder_names_state *state);

/** Whether path is a folder; 0 with *is_out_of_memory set when memory runs out. */
int is_folder(const char *path, int *is_out_of_memory);

/** Removes the file at path; one that cannot be removed stays. */
void remove_file(const char *path);

#endif
