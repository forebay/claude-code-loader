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

static int add_plugin(launch_providers *providers, const runtime_layers_plugin *plugin) {
    providers->now.is_any_enabled |= plugin->standing != RUNTIME_LAYERS_NOT_INSTALLED;
    providers->now.is_any_absent |= plugin->standing != RUNTIME_LAYERS_SERVES;
    switch (plugin->standing) {
    case RUNTIME_LAYERS_SERVES:
        providers->now.is_any_ready = 1;
        return 1;
    case RUNTIME_LAYERS_AWAITED:
        return add_id(&providers->awaited, plugin->id);
    case RUNTIME_LAYERS_NOT_INSTALLED:
        return add_id(&providers->not_installed, plugin->id);
    case RUNTIME_LAYERS_INSTALLED_SINCE:
        return add_id(&providers->installed_since, plugin->id);
    default:
        return 1;
    }
}

int launch_providers_look(spisor_program_layers *layers, launch_providers *providers) {
    runtime_layers_look_answer looked;
    *providers = (launch_providers){{0, 0, 0, NULL, NULL, NULL}, NULL, NULL, NULL};
    int is_known = spisor_program_layers_look(layers, &looked);
    for (size_t index = 0; is_known && index < looked.plugin_count; index++) {
        const runtime_layers_plugin *plugin = &looked.plugins[index];
        is_known = !spisor_program_layers_may_offer(plugin, PROVIDER_CAPABILITY) || add_plugin(providers, plugin);
    }
    spisor_program_layers_release_look(layers, &looked);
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
