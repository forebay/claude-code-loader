#include "environment/sizes.h"

#include <string.h>

#include "spisor/allocation.h"
#include "spisor/file.h"
#include "spisor/json_file.h"
#include "spisor/path.h"
#include "system.h"

static char *path_of(const char *cache, const char *loader_id, const char *name) {
    const char *segments[4] = {cache, "hosts", loader_id, name};
    return spisor_path_join(IS_WINDOWS, segments, name == NULL ? 3 : 4);
}

cJSON *known_sizes(const char *cache, const char *loader_id) {
    char *path = path_of(cache, loader_id, "sizes.json");
    spisor_json_file_state state = SPISOR_JSON_FILE_UNREADABLE;
    cJSON *known = path == NULL ? NULL : spisor_read_json_file(path, &state);
    int is_out_of_memory = path == NULL || state == SPISOR_JSON_FILE_OUT_OF_MEMORY;
    spisor_memory_release(path);
    if (is_out_of_memory || cJSON_IsObject(known)) {
        return known;
    }
    cJSON_Delete(known);
    return cJSON_CreateObject();
}

void keep_sizes(const char *cache, const char *loader_id, const cJSON *known) {
    char *folder = path_of(cache, loader_id, NULL);
    char *path = path_of(cache, loader_id, "sizes.json");
    char *text = cJSON_PrintUnformatted(known);
    if (folder != NULL && path != NULL && text != NULL && spisor_make_directories(folder) == SPISOR_OK) {
        (void)spisor_replace_file(path, (const uint8_t *)text, strlen(text));
    }
    cJSON_free(text);
    spisor_memory_release(path);
    spisor_memory_release(folder);
}
