#include "launch_providers.h"

#include "spisor/allocation.h"

static int add_id(char **ids, const char *id) {
    const char *parts[3] = {*ids == NULL ? "" : *ids, *ids == NULL ? "" : ", ", id};
    char *longer = spisor_joined_text(parts, 3);
    if (longer == NULL) {
        return 0;
    }
    spisor_memory_release(*ids);
    *ids = longer;
    return 1;
}

static int add_offer(launch_providers *providers, const layers_offer *offer) {
    providers->now.is_any_enabled |= offer->standing != LAYERS_NOT_INSTALLED;
    providers->now.is_any_absent |= offer->standing != LAYERS_SERVES;
    switch (offer->standing) {
    case LAYERS_SERVES:
        providers->now.is_any_ready = 1;
        return 1;
    case LAYERS_AWAITED:
        return add_id(&providers->awaited, offer->id);
    case LAYERS_NOT_INSTALLED:
        return add_id(&providers->not_installed, offer->id);
    case LAYERS_INSTALLED_SINCE:
        return add_id(&providers->installed_since, offer->id);
    case LAYERS_STAYS_AWAY:
        break;
    }
    return 1;
}

int launch_providers_look(session_layers *layers, launch_providers *providers) {
    layers_offers offers;
    *providers = (launch_providers){{0, 0, 0, NULL, NULL, NULL}, NULL, NULL, NULL};
    int is_known = layers_look(layers, PROVIDER_CAPABILITY, &offers);
    for (size_t index = 0; is_known && index < offers.count; index++) {
        is_known = add_offer(providers, &offers.list[index]);
    }
    layers_free_offers(&offers);
    providers->now.awaited = providers->awaited;
    providers->now.not_installed = providers->not_installed;
    providers->now.installed_since = providers->installed_since;
    return is_known;
}

void launch_providers_end(launch_providers *providers) {
    spisor_memory_release(providers->awaited);
    spisor_memory_release(providers->not_installed);
    spisor_memory_release(providers->installed_since);
}
