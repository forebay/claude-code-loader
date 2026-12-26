#include "environment/emptied_token.h"

#include "claude.h"
#include "cli/refusal.h"
#include "environment/lines.h"
#include "environment/settings_layers.h"
#include "spisor/allocation.h"
#include "text.h"

#define EMPTIES_TOKEN " empties " CLAUDE_TOKEN_VARIABLE

#define YOUR_ORGANIZATION "Your organization"
#define KEY_IN_BARE_MODE "set " CLAUDE_KEY_VARIABLE ", since " CLAUDE_LABEL " goes by no account in bare mode"

static cJSON *managed_refusal(int is_bare) {
    const char *message = YOUR_ORGANIZATION EMPTIES_TOKEN ", and " CLAUDE_LABEL " has no login of its own, so " MANAGED_END;
    return cli_refusal(&message, 1,
                       is_bare ? KEY_IN_BARE_MODE ", or " MANAGED_ASK
                               : "sign in to " CLAUDE_LABEL " itself with `" CLAUDE_BINARY "`, or " MANAGED_ASK);
}

static cJSON *emptied_refusal(const char *name, int is_bare) {
    const char *message[] = {name, EMPTIES_TOKEN ", and with no login of its own " CLAUDE_LABEL
                                                 " then says that it is not logged in, so nothing was started"};
    const char *fix[] = {"take " CLAUDE_TOKEN_VARIABLE " out of the env in ", name,
                         is_bare ? ", or " KEY_IN_BARE_MODE : ", or sign in to " CLAUDE_LABEL " itself"};
    char *way_out = joined_text(fix, 3);
    cJSON *refusal = way_out == NULL ? NULL : cli_refusal(message, 2, way_out);
    spisor_memory_release(way_out);
    return refusal;
}

int is_token_or_login_left(const cJSON *layers, int is_without_login, int is_bare, cJSON *lines, cJSON **refusal) {
    const cJSON *layer = token_emptying_layer(layers);
    int is_managed = is_managed_layer(layer);
    const char *name = is_managed ? YOUR_ORGANIZATION : json_text(layer, "name");
    const char *line[] = {name, EMPTIES_TOKEN ", so " CLAUDE_LABEL " goes by another login it has"};
    *refusal = NULL;
    if (layer == NULL) {
        return 1;
    }
    if (is_without_login) {
        *refusal = is_managed ? managed_refusal(is_bare) : emptied_refusal(name, is_bare);
        return 0;
    }
    return add_line(lines, line, 2);
}
