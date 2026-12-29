#include "environment/window.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "claude.h"
#include "environment/lines.h"
#include "environment/listing.h"
#include "spisor/allocation.h"
#include "text.h"

#define WINDOW "window"
#define OUTPUT "output"
#define SMALLEST_KNOWN_WINDOW 1000
#define LARGEST_KNOWN_SIZE 1e9

static double count_of(const cJSON *object, const char *name) {
    const cJSON *count = member(object, name);
    return cJSON_IsNumber(count) && count->valuedouble >= 1 ? count->valuedouble : 0;
}

static int is_whole_within(const cJSON *count, double smallest) {
    return cJSON_IsNumber(count) && floor(count->valuedouble) == count->valuedouble && count->valuedouble >= smallest &&
           count->valuedouble <= LARGEST_KNOWN_SIZE;
}

/** The size known of model id, NULL for none or one no model can have. */
static const cJSON *known_size(const cJSON *known, const char *id) {
    const cJSON *size = member(known, id);
    return is_whole_within(member(size, WINDOW), SMALLEST_KNOWN_WINDOW) && is_whole_within(member(size, OUTPUT), 0) ? size
                                                                                                                   : NULL;
}

static int warn_of_unstated(cJSON *warnings, const char *id, const char *tokens) {
    const char *parts[5] = {"the provider of ", id, " does not say how large its context is, so ", tokens,
                            " tokens are assumed: state the real size in the settings of the provider that offers it, or "
                            "set " CLAUDE_WINDOW_VARIABLE};
    return add_line(warnings, parts, 5);
}

static int warn_of_unlisted(cJSON *warnings, const char *id, const char *tokens) {
    const char *parts[5] = {"no provider has listed ", id,
                            " so far, because one is slow or none offers it, so a context of ", tokens,
                            " tokens is assumed until a start finds it listed: check the model map, start again, or set "
                            CLAUDE_WINDOW_VARIABLE};
    return add_line(warnings, parts, 5);
}

static int warn_of_other_case(cJSON *warnings, const char *id, const char *listed, const char *tokens) {
    const char *parts[7] = {"the provider of ", id, " is listed as ", listed, ", so nobody answers for that model and a context of ", tokens,
                            " tokens counts: write the provider in the model map as it is listed"};
    return add_line(warnings, parts, 7);
}

static int warn_of_known(cJSON *warnings, const char *id, const char *tokens) {
    const char *parts[5] = {"no provider has listed ", id, " so far, so its context counts as the ", tokens,
                            " tokens it had at an earlier start"};
    return add_line(warnings, parts, 5);
}

smallest_model told_size(const model_sizes *sizes, const char *id) {
    const cJSON *listed = listed_model(sizes->listing, id);
    const cJSON *known = has_provider_listed(sizes->listing, id) ? NULL : known_size(sizes->known, id);
    if (known != NULL) {
        return (smallest_model){id, count_of(known, WINDOW), count_of(known, OUTPUT)};
    }
    return (smallest_model){id, count_of(listed, CLAUDE_LISTED_WINDOW), count_of(listed, CLAUDE_LISTED_REPLY)};
}

/** The size model `id` counts with, a line added for each that is not listed with one; 0 when memory runs out. */
static int size_of(const model_sizes *sizes, const char *id, smallest_model *size, cJSON *warnings) {
    const cJSON *listed = listed_model(sizes->listing, id);
    char tokens[32];
    *size = told_size(sizes, id);
    int is_known = listed == NULL && size->window > 0;
    if (size->window > 0 && !is_known) {
        return 1;
    }
    size->window = is_known ? size->window : CLAUDE_ASSUMED_WINDOW;
    snprintf(tokens, sizeof tokens, "%.0f", size->window);
    if (sizes->listing == NULL) {
        return 1;
    }
    const char *other_case = listed_in_another_case(sizes->listing, id);
    return other_case != NULL ? warn_of_other_case(warnings, id, other_case, tokens)
           : is_known         ? warn_of_known(warnings, id, tokens)
           : listed == NULL   ? warn_of_unlisted(warnings, id, tokens)
                              : warn_of_unstated(warnings, id, tokens);
}

int smallest_window(const model_sizes *sizes, const cJSON *mapped, smallest_model *smallest, cJSON *warnings) {
    const cJSON *id;
    *smallest = (smallest_model){NULL, 0, 0};
    cJSON_ArrayForEach(id, mapped) {
        smallest_model size;
        if (!size_of(sizes, id->valuestring, &size, warnings)) {
            return 0;
        }
        if (smallest->id == NULL || size.window < smallest->window) {
            *smallest = size;
        }
    }
    return 1;
}

static int is_noted(const cJSON *noted, double window, double output) {
    return count_of(noted, WINDOW) == window && count_of(noted, OUTPUT) == output;
}

static int note_size(cJSON *known, const char *id, double window, double output) {
    cJSON *size = cJSON_CreateObject();
    int made = size != NULL && cJSON_AddNumberToObject(size, WINDOW, window) != NULL &&
               cJSON_AddNumberToObject(size, OUTPUT, output) != NULL;
    cJSON_DeleteItemFromObjectCaseSensitive(known, id);
    if (!made || !cJSON_AddItemToObject(known, id, size)) {
        cJSON_Delete(size);
        return 0;
    }
    return 1;
}

int add_unlisted_known(const model_sizes *sizes, cJSON *ids) {
    int found = 0;
    const cJSON *known;
    cJSON_ArrayForEach(known, sizes->known) {
        if (known_size(sizes->known, known->string) == NULL || has_provider_listed(sizes->listing, known->string)) {
            continue;
        }
        found++;
        if (!holds_text(ids, known->string) && !add_text_to(ids, known->string)) {
            return -1;
        }
    }
    return found;
}

/** Whether the model full may still be offered: it is listed, or its provider listed none and is mapped or may be absent. */
static int may_be_offered(const cJSON *listing, const cJSON *mapped, int is_any_absent, const char *full) {
    return has_provider_listed(listing, full) ? listed_model(listing, full) != NULL : is_any_absent || holds_text(mapped, full);
}

cJSON *ids_of_known(const cJSON *known) {
    cJSON *ids = cJSON_CreateArray();
    const cJSON *size;
    cJSON_ArrayForEach(size, known) {
        if (ids != NULL && !add_text_to(ids, size->string)) {
            cJSON_Delete(ids);
            return NULL;
        }
    }
    return ids;
}

int forget_gone_sizes(cJSON *known, const cJSON *listing, const cJSON *mapped, int is_any_absent) {
    int forgot = 0;
    for (cJSON *size = known->child; size != NULL;) {
        cJSON *next = size->next;
        if (!may_be_offered(listing, mapped, is_any_absent, size->string)) {
            cJSON_Delete(cJSON_DetachItemViaPointer(known, size));
            forgot = 1;
        }
        size = next;
    }
    return forgot;
}

int note_sizes(const cJSON *listing, const cJSON *mapped, cJSON *known, int *is_changed,
                       int *is_whole) {
    const cJSON *id;
    *is_changed = 0;
    *is_whole = 1;
    cJSON_ArrayForEach(id, mapped) {
        const cJSON *model = listed_model(listing, id->valuestring);
        const cJSON *noted = member(known, id->valuestring);
        double window = count_of(model, CLAUDE_LISTED_WINDOW);
        double output = count_of(model, CLAUDE_LISTED_REPLY);
        if (model == NULL) {
            *is_whole = 0;
        } else if (window == 0 && noted != NULL) {
            cJSON_DeleteItemFromObjectCaseSensitive(known, id->valuestring);
            *is_changed = 1;
        } else if (window > 0 && !is_noted(noted, window, output)) {
            *is_changed = 1;
            if (!note_size(known, id->valuestring, window, output)) {
                return 0;
            }
        }
    }
    return 1;
}
