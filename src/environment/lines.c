#include "environment/lines.h"

#include "spisor/allocation.h"
#include "text.h"

static cJSON *line_of(const char *const *parts, size_t count) {
    char *text = joined_text(parts, count);
    cJSON *line = text == NULL ? NULL : cJSON_CreateString(text);
    spisor_memory_release(text);
    return line;
}

int add_line(cJSON *lines, const char *const *parts, size_t count) {
    cJSON *line = line_of(parts, count);
    if (line != NULL && cJSON_AddItemToArray(lines, line)) {
        return 1;
    }
    cJSON_Delete(line);
    return 0;
}

int add_first_line(cJSON *lines, const char *const *parts, size_t count) {
    cJSON *line = line_of(parts, count);
    if (line != NULL && cJSON_InsertItemInArray(lines, 0, line)) {
        return 1;
    }
    cJSON_Delete(line);
    return 0;
}
