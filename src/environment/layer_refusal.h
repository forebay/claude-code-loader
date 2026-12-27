#ifndef ENVIRONMENT_LAYER_REFUSAL_H
#define ENVIRONMENT_LAYER_REFUSAL_H

#include <stddef.h>

#include "cJSON.h"

/** A variable that has Claude Code go past the front door, told as "<settings> sets <name><effect>". */
typedef struct detour {
    const char *name;
    const char *effect;
    /** What a user does about it, as "<remedy><name><remedy_end><settings>". */
    const char *remedy;
    const char *remedy_end;
} detour;

/** Whether Claude Code may go by layer, one of claude_settings_layers. */
int may_count(const cJSON *layer);

/** Whether Claude Code may go by layer before the settings it is handed of this program's own (own_settings.h). */
int may_outrank_ours(const cJSON *layer);

/** cli_refusal with a fix of fix_count parts as well; NULL when memory runs out. */
cJSON *refusal_with_fix(const char *const *message, size_t count, const char *const *fix, size_t fix_count);

/** The refusal of layer, which sets the variable of found, in the words for whose it is; NULL when memory runs out. */
cJSON *detour_refusal(const cJSON *layer, const detour *found);

#endif
