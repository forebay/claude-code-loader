#include "environment/emptied_token.h"

#include "claude.h"
#include "cli/refusal.h"
#include "environment/lines.h"
#include "environment/settings_layers.h"
#include "spisor/allocation.h"
#include "text.h"

#define EMPTIES_TOKEN " empties " CLAUDE_TOKEN_VARIABLE

static cJSON *emptied_refusal(const char *name) {
    const char *message[] = {name, EMPTIES_TOKEN ", and with no login of its own " CLAUDE_LABEL
                                                 " then says that it is not logged in, so nothing was started"};
    const char *fix[] = {"take " CLAUDE_TOKEN_VARIABLE " out of the env in ", name, ", or sign in to " CLAUDE_LABEL " itself"};
    char *way_out = joined_text(fix, 3);
    cJSON *refusal = way_out == NULL ? NULL : cli_refusal(message, 2, way_out);
    spisor_memory_release(way_out);
    return refusal;
}

int is_token_or_login_left(const cJSON *layers, int is_without_login, cJSON *lines, cJSON **refusal) {
    const char *line[] = {token_emptied_by(layers), EMPTIES_TOKEN ", so " CLAUDE_LABEL " goes by another login it has"};
    *refusal = NULL;
    if (line[0] == NULL) {
        return 1;
    }
    if (is_without_login) {
        *refusal = emptied_refusal(line[0]);
        return 0;
    }
    return add_line(lines, line, 2);
}
