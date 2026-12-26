#include "environment/warnings.h"

#include <string.h>

#include "claude.h"
#include "environment/lines.h"
#include "spisor/allocation.h"
#include "text.h"

static int add_name(char **names, const char *name) {
    const char *parts[3] = {*names == NULL ? "" : *names, *names == NULL ? "" : ", ", name};
    char *longer = joined_text(parts, 3);
    spisor_memory_release(*names);
    *names = longer;
    return longer != NULL;
}

static int warn_of_missing(cJSON *warnings, const char *names, const char *loader_id) {
    int is_one = strchr(names, ',') == NULL;
    const char *parts[4] = {names,
                            is_one ? " is enabled and not installed, so a prompt no other provider answers is refused: install it or "
                                     "disable it, then close every window of "
                                   : " are enabled and not installed, so a prompt no other provider answers is refused: install "
                                     "them or disable them, then close every window of ",
                            loader_id, " and start again"};
    return add_first_line(warnings, parts, 4);
}

static int warn_of_installed_since(cJSON *warnings, const char *names, const char *loader_id) {
    const char *parts[4] = {names,
                            " was installed only after this session began, so a prompt no other provider answers is refused: "
                            "close every window of ",
                            loader_id, " and start again"};
    return add_first_line(warnings, parts, 4);
}

int warn_of_missing_login(const cJSON *own_login, int is_bare, cJSON *warnings) {
    char *names = NULL;
    int warned = 1;
    const cJSON *slot;
    cJSON_ArrayForEach(slot, own_login) {
        if (!add_name(&names, slot->string)) {
            return 0;
        }
    }
    if (names != NULL) {
        const char *parts[3] = {names, cJSON_GetArraySize(own_login) == 1 ? " is" : " are",
                                is_bare ? " set to your own login, but " CLAUDE_LABEL " goes by no account in bare mode: start it without "
                                          CLAUDE_BARE_ARGUMENT " and " CLAUDE_BARE_VARIABLE ", or set " CLAUDE_KEY_VARIABLE
                                        : " set to your own login, but " CLAUDE_LABEL " has none: sign in to " CLAUDE_LABEL
                                          " itself, then start it again"};
        warned = add_first_line(warnings, parts, 3);
    }
    spisor_memory_release(names);
    return warned;
}

int warn_of_vendor(const char *loader_id, const session_providers *providers, cJSON *warnings) {
    if (providers->not_installed != NULL) {
        return warn_of_missing(warnings, providers->not_installed, loader_id);
    }
    return providers->installed_since == NULL || warn_of_installed_since(warnings, providers->installed_since, loader_id);
}
