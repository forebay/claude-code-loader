#ifndef ENTRY_H
#define ENTRY_H

#include "cJSON.h"

/**
 * What this program puts into Claude Code, as an array of changes: {kind: "directory", path}, {kind: "file", path,
 * content} and {kind: "json-key", file, key, value}. It is a plugin of Claude Code's own in root, two hooks of which start
 * starter, the program that finds the installed one, for the host id, and two members of the settings in home that turn
 * it on. Freed by the caller; NULL when memory runs out.
 */
cJSON *claude_entry(const char *home, const char *root, const char *starter, const char *id);

#endif
