#include "environment/managed_settings.h"

#include <string.h>

#include "folder_names.h"
#include "spisor/allocation.h"
#include "spisor/path.h"
#include "system.h"
#include "text.h"

#define MANAGED_FILE "managed-settings.json"
#define MANAGED_FOLDER "managed-settings.d"
#define SETTINGS_ENDING ".json"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#define POLICY_KEY "SOFTWARE\\Policies\\ClaudeCode"
#define POLICY_VALUE "Settings"
#define MOST_READS 3

managed_place claude_managed_place(int is_on_mac) {
    (void)is_on_mac;
    return (managed_place){"C:\\Program Files\\ClaudeCode",
                           {HKEY_LOCAL_MACHINE, "the value " POLICY_VALUE " of HKLM\\" POLICY_KEY},
                           {HKEY_CURRENT_USER, "the value " POLICY_VALUE " of HKCU\\" POLICY_KEY}};
}

/** The text of the value, freed, with why there is none in *status. */
static wchar_t *read_value(HKEY root, LSTATUS *status) {
    const DWORD kinds = RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND;
    DWORD size = 0;
    wchar_t *text = NULL;
    *status = RegGetValueW(root, L"" POLICY_KEY, L"" POLICY_VALUE, kinds, NULL, NULL, &size);
    for (int read = 0; read < MOST_READS && (*status == ERROR_SUCCESS || *status == ERROR_MORE_DATA); read++) {
        spisor_memory_release(text);
        text = spisor_memory_allocate(size + sizeof *text);
        if (text == NULL) {
            *status = ERROR_NOT_ENOUGH_MEMORY;
            return NULL;
        }
        *status = RegGetValueW(root, L"" POLICY_KEY, L"" POLICY_VALUE, kinds, NULL, text, &size);
        if (*status == ERROR_SUCCESS) {
            return text;
        }
    }
    spisor_memory_release(text);
    return NULL;
}

static cJSON *parse_value(const wchar_t *text, settings_file_state *state) {
    int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, NULL, 0, NULL, NULL);
    char *bytes = size <= 0 ? NULL : spisor_memory_allocate((size_t)size);
    *state = size <= 0 ? SETTINGS_FILE_UNREADABLE : SETTINGS_FILE_OUT_OF_MEMORY;
    if (bytes == NULL) {
        return NULL;
    }
    (void)WideCharToMultiByte(CP_UTF8, 0, text, -1, bytes, size, NULL, NULL);
    cJSON *held = parse_settings_json((const uint8_t *)bytes, strlen(bytes), state);
    spisor_memory_release(bytes);
    return held;
}

cJSON *read_managed_registry(const managed_registry_key *key, settings_file_state *state) {
    LSTATUS status = ERROR_FILE_NOT_FOUND;
    wchar_t *text = key->root == NULL ? NULL : read_value((HKEY)key->root, &status);
    if (text == NULL) {
        *state = status == ERROR_FILE_NOT_FOUND      ? SETTINGS_FILE_READ
                 : status == ERROR_NOT_ENOUGH_MEMORY ? SETTINGS_FILE_OUT_OF_MEMORY
                                                     : SETTINGS_FILE_UNREADABLE;
        return NULL;
    }
    cJSON *held = parse_value(text, state);
    spisor_memory_release(text);
    return held;
}

#else

managed_place claude_managed_place(int is_on_mac) {
    return (managed_place){is_on_mac ? "/Library/Application Support/ClaudeCode" : "/etc/claude-code", {NULL, NULL}, {NULL, NULL}};
}

cJSON *read_managed_registry(const managed_registry_key *key, settings_file_state *state) {
    (void)key;
    *state = SETTINGS_FILE_READ;
    return NULL;
}

#endif

static int is_settings_name(const char *name) {
    size_t length = strlen(name);
    size_t ending = strlen(SETTINGS_ENDING);
    return name[0] != '.' && length > ending && strcmp(name + length - ending, SETTINGS_ENDING) == 0;
}

static int add_whole(cJSON *files, const char *folder) {
    const char *segments[2] = {folder, MANAGED_FILE};
    char *path = spisor_path_join(IS_WINDOWS, segments, 2);
    int is_added = path != NULL && add_text_to(files, path);
    spisor_memory_release(path);
    return is_added;
}

/** @implNote Measured with Claude Code 2.1.358: it passes by a folder called as a file would be. */
static int add_part(cJSON *files, const char *folder, const char *name) {
    const char *segments[3] = {folder, MANAGED_FOLDER, name};
    char *path = spisor_path_join(IS_WINDOWS, segments, 3);
    int is_out_of_memory = path == NULL;
    int is_added = path != NULL && (is_folder(path, &is_out_of_memory) || (!is_out_of_memory && add_text_to(files, path)));
    spisor_memory_release(path);
    return is_added;
}

static int add_parts(cJSON *files, const char *folder, const cJSON *names) {
    const cJSON *name;
    cJSON_ArrayForEach(name, names) {
        if (is_settings_name(name->valuestring) && !add_part(files, folder, name->valuestring)) {
            return 0;
        }
    }
    return 1;
}

cJSON *managed_settings_files(const char *folder, settings_file_state *state) {
    const char *parts[2] = {folder, MANAGED_FOLDER};
    char *part_folder = spisor_path_join(IS_WINDOWS, parts, 2);
    folder_names_state listed = FOLDER_NAMES_OUT_OF_MEMORY;
    cJSON *names = part_folder == NULL ? NULL : folder_names(part_folder, &listed);
    cJSON *files = names == NULL ? NULL : cJSON_CreateArray();
    *state = listed == FOLDER_NAMES_UNREADABLE ? SETTINGS_FILE_UNREADABLE : SETTINGS_FILE_OUT_OF_MEMORY;
    if (files != NULL && add_whole(files, folder) && add_parts(files, folder, names)) {
        *state = SETTINGS_FILE_READ;
    } else {
        cJSON_Delete(files);
        files = NULL;
    }
    cJSON_Delete(names);
    spisor_memory_release(part_folder);
    return files;
}
