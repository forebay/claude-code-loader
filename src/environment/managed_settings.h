#ifndef ENVIRONMENT_MANAGED_SETTINGS_H
#define ENVIRONMENT_MANAGED_SETTINGS_H

#include "cJSON.h"
#include "settings_file.h"

/** A key of the Windows registry: `root`, an HKEY, NULL for none, and what the user is told its value is. */
typedef struct managed_registry_key {
    void *root;
    const char *name;
} managed_registry_key;

/** Where an organization keeps the settings it manages: a folder, NULL for none, and the registry of the machine and the user. */
typedef struct managed_place {
    const char *folder;
    managed_registry_key machine_key;
    managed_registry_key user_key;
} managed_place;

/** Where Claude Code looks for them on this computer. */
managed_place claude_managed_place(int is_on_mac);

/**
 * The paths of the managed settings files in folder, the one that wins last: `managed-settings.json`, there or not, then
 * each `*.json` of `managed-settings.d` by its name, but a hidden one and a folder. An array freed by the caller; NULL
 * with *state set to SETTINGS_FILE_UNREADABLE when the folder does not say what it holds, or to
 * SETTINGS_FILE_OUT_OF_MEMORY.
 */
cJSON *managed_settings_files(const char *folder, settings_file_state *state);

/** What the settings below key hold, as read_settings_file answers a file's; none on another system than Windows. */
cJSON *read_managed_registry(const managed_registry_key *key, settings_file_state *state);

#endif
