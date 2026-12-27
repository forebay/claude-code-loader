#ifndef ENVIRONMENT_CARRIED_SETTINGS_H
#define ENVIRONMENT_CARRIED_SETTINGS_H

#include "cJSON.h"

/**
 * Sets over environment what layers (settings_layers.h) set and Claude Code would no longer take from them: the models and
 * the headers (CLAUDE_MODEL_PREFIXES), and what a proxy is not asked for, which this program's own settings
 * replace. With is_host_ours, once Claude Code is started with CLAUDE_HOST_VARIABLE, the proxies as well. 0 when memory runs out.
 *
 * @implNote A proxy a repository names is left out then, as Claude Code itself does, since before the user trusts the folder
 * it would not go by it, and it goes by a variable at once. For the same reason
 * nothing is carried that names a login or where one lies.
 */
int carry_settings(cJSON *environment, const cJSON *layers, int is_host_ours);

/** The one of layers that names a proxy carry_settings leaves out, borrowed; NULL for none. */
const cJSON *layer_with_untaken_proxy(const cJSON *layers);

#endif
