#include "environment/gateway_sign_in.h"

#include "claude.h"
#include "environment/layer_refusal.h"
#include "front_door.h"
#include "text.h"

#define EFFECT ", with which " CLAUDE_LABEL " signs in to a gateway, past " FRONT_DOOR_PLUGIN

int is_gateway_unasked(const cJSON *layers, cJSON **refusal) {
    const cJSON *layer;
    *refusal = NULL;
    cJSON_ArrayForEach(layer, layers) {
        const char *setting = json_text(layer, "gatewaySetting");
        if (setting != NULL && may_count(layer)) {
            *refusal = detour_refusal(layer, &(detour){setting, EFFECT, "start " CLAUDE_LABEL " with `" CLAUDE_BINARY "`, or sign out there with `/logout` and take ", " out of "});
            return 0;
        }
    }
    return 1;
}
