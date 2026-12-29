#include "environment/window.h"

#include <ctype.h>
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
#define TOKENS_SIZE 32

static void write_tokens(char *text, double count) {
    snprintf(text, TOKENS_SIZE, "%.0f", count);
}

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

static int warn_of_known(cJSON *warnings, const char *id, const char *tokens) {
    const char *parts[5] = {"no provider has listed ", id, " so far, so its context counts as the ", tokens,
                            " tokens it had at an earlier start"};
    return add_line(warnings, parts, 5);
}

smallest_model told_size(const model_sizes *sizes, const char *id) {
    const cJSON *listed = listed_model(sizes->listing, id);
    const cJSON *known = listed == NULL ? known_size(sizes->known, id) : NULL;
    if (known != NULL) {
        return (smallest_model){id, count_of(known, WINDOW), count_of(known, OUTPUT)};
    }
    return (smallest_model){id, count_of(listed, CLAUDE_LISTED_WINDOW), count_of(listed, CLAUDE_LISTED_REPLY)};
}

static const char *own_id(const char *full) {
    return strchr(full, ':') + 1;
}

const char *counted_id(const model_sizes *sizes, const char *full) {
    double own = told_size(sizes, own_id(full)).window;
    int is_known = known_size(sizes->known, full) != NULL;
    int is_by_full = listed_model(sizes->listing, full) != NULL || (is_known && (own == 0 || told_size(sizes, full).window < own));
    return is_by_full ? full : own_id(full);
}

/** Whether the listing leaves open which of two sizes is that of the chosen model full. */
static int is_open(const model_sizes *sizes, const char *full) {
    double own = told_size(sizes, own_id(full)).window;
    return listed_model(sizes->listing, full) == NULL && known_size(sizes->known, full) != NULL && own > 0 &&
           told_size(sizes, full).window != own;
}

/** The id the listing holds that differs from full in the case of its provider alone; NULL for none. */
static const char *listed_in_another_case(const model_sizes *sizes, const char *full) {
    size_t length = (size_t)(own_id(full) - full);
    const cJSON *model;
    cJSON_ArrayForEach(model, member(sizes->listing, "data")) {
        const char *id = json_text(model, "id");
        size_t same = 0;
        while (id != NULL && same < length && tolower((unsigned char)id[same]) == tolower((unsigned char)full[same])) {
            same++;
        }
        if (same == length && strncmp(id, full, length) != 0 && strcmp(id + length, full + length) == 0) {
            return id;
        }
    }
    return NULL;
}

/** The first chosen model that counts by id and is_so, borrowed; NULL for none. */
static const char *chosen_that(const model_sizes *sizes, const char *id, int (*is_so)(const model_sizes *, const char *)) {
    const cJSON *full;
    cJSON_ArrayForEach(full, sizes->chosen) {
        if (strcmp(counted_id(sizes, full->valuestring), id) == 0 && is_so(sizes, full->valuestring)) {
            return full->valuestring;
        }
    }
    return NULL;
}

static int is_misspelt(const model_sizes *sizes, const char *full) {
    return listed_model(sizes->listing, own_id(full)) == NULL && listed_model(sizes->listing, full) == NULL &&
           listed_in_another_case(sizes, full) != NULL;
}

static int warn_of_open_size(cJSON *warnings, const model_sizes *sizes, const char *full) {
    char known[TOKENS_SIZE];
    char own[TOKENS_SIZE];
    const char *parts[9] = {"no provider has listed ", full, " by that name so far: it had ", known,
                            " tokens at an earlier start, and ", own_id(full), ", which may be the model of another provider, has ",
                            own, ", so the smaller context counts"};
    write_tokens(known, told_size(sizes, full).window);
    write_tokens(own, told_size(sizes, own_id(full)).window);
    return add_line(warnings, parts, 9);
}

static int warn_of_misspelt(cJSON *warnings, const model_sizes *sizes, const char *full, const char *tokens) {
    const char *parts[7] = {"no provider of the name in ", full, " is on, but ", listed_in_another_case(sizes, full),
                            " is listed, so a context of ", tokens,
                            " tokens counts: write the provider in the model map as it is listed"};
    return add_line(warnings, parts, 7);
}

/** Says why model `id`, which the listing holds in no size of its own, counts with tokens; 0 when memory runs out. */
static int warn_of_size(cJSON *warnings, const model_sizes *sizes, const char *id, int is_known, const char *tokens) {
    const char *misspelt = chosen_that(sizes, id, is_misspelt);
    const char *open = chosen_that(sizes, id, is_open);
    if (misspelt != NULL) {
        return warn_of_misspelt(warnings, sizes, misspelt, tokens);
    }
    if (open != NULL) {
        return warn_of_open_size(warnings, sizes, open);
    }
    return is_known                                     ? warn_of_known(warnings, id, tokens)
           : listed_model(sizes->listing, id) == NULL ? warn_of_unlisted(warnings, id, tokens)
                                                        : warn_of_unstated(warnings, id, tokens);
}

/** The size model `id` counts with, a line added for each that is not listed with one; 0 when memory runs out. */
static int size_of(const model_sizes *sizes, const char *id, smallest_model *size, cJSON *warnings) {
    char tokens[TOKENS_SIZE];
    *size = told_size(sizes, id);
    int is_told = size->window > 0;
    if (is_told && listed_model(sizes->listing, id) != NULL) {
        const char *open = chosen_that(sizes, id, is_open);
        return open == NULL || warn_of_open_size(warnings, sizes, open);
    }
    size->window = is_told ? size->window : CLAUDE_ASSUMED_WINDOW;
    write_tokens(tokens, size->window);
    return sizes->listing == NULL || warn_of_size(warnings, sizes, id, is_told, tokens);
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
        if (known_size(sizes->known, known->string) == NULL || listed_model(sizes->listing, known->string) != NULL) {
            continue;
        }
        found++;
        if (!holds_text(ids, known->string) && !add_text_to(ids, known->string)) {
            return -1;
        }
    }
    return found;
}

int forget_other_sizes(cJSON *known, const cJSON *ids, const cJSON *chosen) {
    int forgot = 0;
    for (cJSON *size = known->child; size != NULL;) {
        cJSON *next = size->next;
        if (!holds_text(ids, size->string) && !holds_text(chosen, size->string)) {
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
