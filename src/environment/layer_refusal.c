#include "environment/layer_refusal.h"

#include "claude.h"
#include "cli/refusal.h"
#include "environment/settings_layers.h"
#include "spisor/allocation.h"
#include "text.h"

#define NOT_STARTED ", so nothing was started"
#define EVERY_ARGUMENT "every " CLAUDE_SETTINGS_ARGUMENT

int may_count(const cJSON *layer) {
    return !is_passed_over(layer) || is_doubtful_layer(layer);
}

int may_outrank_ours(const cJSON *layer) {
    return may_count(layer) && (is_managed_layer(layer) || is_doubtful_layer(layer));
}

cJSON *refusal_with_fix(const char *const *message, size_t count, const char *const *fix, size_t fix_count) {
    char *way_out = joined_text(fix, fix_count);
    cJSON *refusal = way_out == NULL ? NULL : cli_refusal(message, count, way_out);
    spisor_memory_release(way_out);
    return refusal;
}

/** The refusal of message, of count parts, that tells to do the remedy of found where the settings called name are. */
static cJSON *remediable_refusal(const char *const *message, size_t count, const detour *found, const char *name, const char *also) {
    const char *fix[] = {found->remedy, found->name, found->remedy_end, name, also};
    return refusal_with_fix(message, count, fix, sizeof fix / sizeof *fix);
}

cJSON *managed_refusal(const char *const *message, size_t count, const char *fix) {
    cJSON *refusal = cli_refusal(message, count, fix);
    if (refusal != NULL && cJSON_AddTrueToObject(refusal, "isManaged") == NULL) {
        cJSON_Delete(refusal);
        return NULL;
    }
    return refusal;
}

static cJSON *managed_detour_refusal(const detour *found) {
    const char *message[] = {"Your organization sets ", found->name, found->effect, ", so " MANAGED_END};
    return managed_refusal(message, sizeof message / sizeof *message, MANAGED_WAY_OUT);
}

static cJSON *doubtful_refusal(const cJSON *layer, const detour *found) {
    int is_behind = is_behind_options(layer);
    const char *message[] = {is_behind ? "a " CLAUDE_SETTINGS_ARGUMENT " behind -- sets "
                                       : "a " CLAUDE_SETTINGS_ARGUMENT " beside an option cc does not know sets ",
                             found->name, found->effect,
                             is_behind ? ", and whether " CLAUDE_LABEL " goes by it or takes it for a word of the prompt cannot be told"
                                       : ", and whether " CLAUDE_LABEL " goes by it cannot be told",
                             NOT_STARTED};
    return remediable_refusal(message, sizeof message / sizeof *message, found, EVERY_ARGUMENT,
                              is_behind ? ", or leave it out of the prompt" : ", or leave the option cc does not know out");
}

cJSON *detour_refusal(const cJSON *layer, const detour *found) {
    const char *name = json_text(layer, "name");
    const char *message[] = {name, " sets ", found->name, found->effect, NOT_STARTED};
    return is_managed_layer(layer)    ? managed_detour_refusal(found)
           : is_doubtful_layer(layer) ? doubtful_refusal(layer, found)
                                      : remediable_refusal(message, sizeof message / sizeof *message, found, name, "");
}
