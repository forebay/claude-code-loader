#include "environment/sandbox_paths.h"

#include "claude.h"
#include "spisor/allocation.h"
#include "spisor/path.h"
#include "system.h"
#include "text.h"

static int is_of_the_home(const char *path) {
    return path[0] == '~' && (path[1] == '\0' || path[1] == '/' || (IS_WINDOWS && path[1] == '\\'));
}

/** Writes the text of path out; nothing for what is no text. */
static int write_out_path(cJSON *path, const char *folder) {
    const char *text = cJSON_GetStringValue(path);
    if (text == NULL || text[0] == '/' || is_of_the_home(text) || spisor_path_is_absolute(IS_WINDOWS, text)) {
        return 1;
    }
    const char *segments[2] = {folder, text};
    char *whole = spisor_path_join(IS_WINDOWS, segments, 2);
    int is_written = whole != NULL && cJSON_SetValuestring(path, whole) != NULL;
    spisor_memory_release(whole);
    return is_written;
}

/** Writes out each entry of list, a path or an object that has one. */
static int write_out_list(const cJSON *list, const char *folder) {
    int are_written = 1;
    cJSON *entry;
    cJSON_ArrayForEach(entry, list) {
        cJSON *path = cJSON_IsObject(entry) ? cJSON_GetObjectItemCaseSensitive(entry, "path") : entry;
        are_written = are_written && write_out_path(path, folder);
    }
    return are_written;
}

int write_out_sandbox_paths(cJSON *settings, const char *folder) {
    static const char *const LISTS[] = CLAUDE_SANDBOX_PATH_LISTS;
    const cJSON *sandbox = member(settings, CLAUDE_SANDBOX_SETTING);
    const cJSON *paths = member(sandbox, "filesystem");
    int are_written = write_out_list(member(member(sandbox, "credentials"), "files"), folder);
    for (size_t index = 0; index < sizeof LISTS / sizeof *LISTS; index++) {
        are_written = are_written && write_out_list(member(paths, LISTS[index]), folder);
    }
    return are_written;
}
