#include "environment/settings_rules.h"

#include <string.h>

#include "claude.h"
#include "environment/settings_layers.h"
#include "spisor/allocation.h"
#include "spisor/path.h"
#include "system.h"
#include "text.h"

#define RULE_OF_A_FOLDER "(/"
#define PATTERN_CHARACTERS "[]*?\\"

/** folder as a rule writes one from the root on, `/c/name` for a drive, freed; NULL when memory runs out. */
static char *folder_in_rule(const char *folder) {
    int has_drive = IS_WINDOWS && folder[0] != '\0' && folder[1] == ':';
    char *written = spisor_memory_allocate(2 * strlen(folder) + 2);
    char *end = written;
    if (written == NULL) {
        return NULL;
    }
    if (has_drive) {
        *end++ = '/';
        *end++ = folder[0] >= 'A' && folder[0] <= 'Z' ? (char)(folder[0] - 'A' + 'a') : folder[0];
    }
    for (const char *from = folder + (has_drive ? 2 : 0); *from != '\0'; from++) {
        int is_separator = *from == '/' || (IS_WINDOWS && *from == '\\');
        if (!is_separator && strchr(PATTERN_CHARACTERS, *from) != NULL) {
            *end++ = '\\';
        }
        *end++ = is_separator ? '/' : *from;
    }
    while (end > written && end[-1] == '/') {
        end--;
    }
    *end = '\0';
    return written;
}

/** The slash rule begins its path with when it is read from the folder of its file; NULL for another rule. */
static const char *folders_slash(const char *rule) {
    static const char *const TOOLS[] = {"Read", "Edit", "Write", "NotebookEdit", "Glob", "Grep"};
    size_t length = strcspn(rule, "(");
    for (size_t index = 0; index < sizeof TOOLS / sizeof *TOOLS; index++) {
        if (strlen(TOOLS[index]) == length && strncmp(TOOLS[index], rule, length) == 0 &&
            strncmp(rule + length, RULE_OF_A_FOLDER, strlen(RULE_OF_A_FOLDER)) == 0 && rule[length + 2] != '/') {
            return rule + length + 1;
        }
    }
    return NULL;
}

static int write_out_rule(cJSON *rule, const char *folder) {
    const char *text = cJSON_GetStringValue(rule);
    const char *slash = text == NULL ? NULL : folders_slash(text);
    if (slash == NULL) {
        return 1;
    }
    size_t begun = (size_t)(slash - text);
    char *whole = spisor_memory_allocate(strlen(text) + strlen(folder) + 2);
    if (whole == NULL) {
        return 0;
    }
    memcpy(whole, text, begun);
    whole[begun] = '/';
    strcpy(whole + begun + 1, folder);
    strcat(whole, slash);
    int is_written = cJSON_SetValuestring(rule, whole) != NULL;
    spisor_memory_release(whole);
    return is_written;
}

static int write_out_lists(cJSON *settings, const char *folder) {
    static const char *const LISTS[] = CLAUDE_PERMISSION_LISTS;
    int are_written = 1;
    for (size_t index = 0; index < sizeof LISTS / sizeof *LISTS; index++) {
        const cJSON *list = member(member(settings, CLAUDE_PERMISSIONS_SETTING), LISTS[index]);
        cJSON *rule;
        cJSON_ArrayForEach(rule, list) {
            are_written = are_written && write_out_rule(rule, folder);
        }
    }
    return are_written;
}

int write_out_rules(cJSON *settings, const char *folder, const char *given) {
    if (given == NULL || given[0] == '\0' || is_json_argument(given)) {
        return 1;
    }
    const char *segments[3] = {folder, given, ".."};
    int is_absolute = spisor_path_is_absolute(IS_WINDOWS, given);
    char *path = spisor_path_join(IS_WINDOWS, segments + is_absolute, 3 - (size_t)is_absolute);
    char *in_rule = path == NULL ? NULL : folder_in_rule(path);
    int are_written = in_rule != NULL && write_out_lists(settings, in_rule);
    spisor_memory_release(in_rule);
    spisor_memory_release(path);
    return are_written;
}
