#include "environment/inner_claude.h"

#include <string.h>

#include "claude.h"
#include "environment/lines.h"
#include "environment/settings_layers.h"
#include "text.h"

#define BEFORE_A_COMMAND " \t\r\n;&|(\"'`"
#define AFTER_A_COMMAND BEFORE_A_COMMAND ")<>"

/** Whether command runs Claude Code by its name alone. */
static int runs_claude(const char *command) {
    size_t length = strlen(CLAUDE_BINARY);
    for (const char *found = strstr(command, CLAUDE_BINARY); found != NULL; found = strstr(found + length, CLAUDE_BINARY)) {
        if ((found == command || strchr(BEFORE_A_COMMAND, found[-1]) != NULL) && strchr(AFTER_A_COMMAND, found[length]) != NULL) {
            return 1;
        }
    }
    return 0;
}

static int holds_command(const cJSON *hooks) {
    const char *command = json_text(hooks, CLAUDE_HOOK_COMMAND);
    const cJSON *part;
    if (command != NULL && runs_claude(command)) {
        return 1;
    }
    cJSON_ArrayForEach(part, hooks) {
        if (holds_command(part)) {
            return 1;
        }
    }
    return 0;
}

int starts_claude_in_hook(const cJSON *settings) {
    return holds_command(member(settings, CLAUDE_HOOKS_SETTING));
}

int warn_of_inner_claude(const cJSON *layers, cJSON *lines) {
    int are_told = 1;
    const cJSON *layer;
    cJSON_ArrayForEach(layer, layers) {
        const char *line[] = {"A hook in ", json_text(layer, "name"), " starts `" CLAUDE_BINARY "`, which is not signed in inside "
                              "this session; have it start `cc` with the same arguments instead"};
        int is_told = is_passed_over(layer) || !cJSON_IsTrue(member(layer, "startsClaude"));
        are_told = are_told && (is_told || add_line(lines, line, sizeof line / sizeof *line));
    }
    return are_told;
}
