#include "environment/emptied_token.h"

#include "claude.h"
#include "environment/layer_refusal.h"
#include "environment/lines.h"
#include "environment/settings_layers.h"
#include "text.h"

#define EMPTIES_TOKEN " empties " CLAUDE_TOKEN_VARIABLE

#define YOUR_ORGANIZATION "Your organization"
#define KEY_IN_BARE_MODE "set " CLAUDE_KEY_VARIABLE ", since " CLAUDE_LABEL " goes by no account in bare mode"

static cJSON *managed_token_refusal(int is_bare) {
    const char *message = YOUR_ORGANIZATION EMPTIES_TOKEN ", and " CLAUDE_LABEL " has no login of its own, so " MANAGED_END;
    return managed_refusal(&message, 1,
                           is_bare ? KEY_IN_BARE_MODE ", or " MANAGED_ASK
                                   : "sign in to " CLAUDE_LABEL " itself with `" CLAUDE_BINARY "`, or " MANAGED_ASK);
}

int is_token_or_login_left(const cJSON *layers, int is_without_login, int is_bare, cJSON *lines, cJSON **refusal) {
    const cJSON *layer = token_emptying_layer(layers);
    int is_managed = is_managed_layer(layer);
    const char *name = is_managed ? YOUR_ORGANIZATION : json_text(layer, "name");
    const char *line[] = {name, EMPTIES_TOKEN ", so " CLAUDE_LABEL " goes by another login it has"};
    *refusal = NULL;
    if (layer == NULL || (is_without_login && !is_managed)) {
        return 1;
    }
    if (is_without_login) {
        *refusal = managed_token_refusal(is_bare);
        return 0;
    }
    return add_line(lines, line, 2);
}
