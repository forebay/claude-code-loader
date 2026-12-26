#ifndef SETTINGS_FILE_H
#define SETTINGS_FILE_H

#include "cJSON.h"

/**
 * What a settings file of Claude Code's holds, freed by the caller; NULL for one that is not there or holds no JSON, or
 * with *is_out_of_memory set to 1.
 *
 * @implNote Claude Code reads a file with a byte order mark, and one in UTF-16 with its mark too, which is what `>` writes
 * in the PowerShell Windows comes with, so what such a file says counts.
 */
cJSON *read_settings_file(const char *path, int *is_out_of_memory);

#endif
