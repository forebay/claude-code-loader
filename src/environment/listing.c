#include "environment/listing.h"

#include <string.h>

#include "claude.h"
#include "download/fetch.h"
#include "environment/full_id.h"
#include "spisor/allocation.h"
#include "stoppable_fetch.h"
#include "text.h"

#define ANSWER_BYTE_LIMIT (8u * 1024u * 1024u)

/** The JSON a GET of the url the parts make answers with a 2xx, or NULL. */
static cJSON *answered_json(const char *const *parts, size_t count, unsigned deadline_milliseconds) {
    char *url = spisor_joined_text(parts, count);
    download_request request;
    download_answer answer;
    cJSON *json = NULL;
    if (url == NULL) {
        return NULL;
    }
    memset(&request, 0, sizeof request);
    memset(&answer, 0, sizeof answer);
    request.size = sizeof request;
    answer.size = sizeof answer;
    request.url = url;
    request.deadline_milliseconds = deadline_milliseconds;
    request.limited = 1;
    request.byte_limit = ANSWER_BYTE_LIMIT;
    fetch_until_stopped(&request, &answer);
    if (answer.outcome == DOWNLOAD_RECEIVED && answer.body != NULL) {
        json = cJSON_ParseWithLength((const char *)answer.body, (size_t)answer.bytes);
    }
    download_answer_release(&answer);
    spisor_memory_release(url);
    return json;
}

cJSON *front_door_listing(const char *address, unsigned deadline_milliseconds) {
    const char *parts[2] = {address, CLAUDE_MODELS_PATH};
    return answered_json(parts, 2, deadline_milliseconds);
}

cJSON *front_door_model(const char *address, const char *name, unsigned deadline_milliseconds) {
    const char *parts[3] = {address, CLAUDE_MODELS_PATH "/", name};
    return answered_json(parts, 3, deadline_milliseconds);
}

typedef int (*listing_match)(const char *full, const char *provider, const char *id);

/** The first entry of a provider that matches full; NULL for none. */
static const cJSON *entry_that(const cJSON *listing, const char *full, listing_match is_match) {
    const cJSON *model;
    cJSON_ArrayForEach(model, member(listing, "data")) {
        const char *provider = json_text(model, "provider");
        const char *id = json_text(model, "id");
        if (provider != NULL && id != NULL && is_match(full, provider, id)) {
            return model;
        }
    }
    return NULL;
}

static int is_listed_by_id(const char *full, const char *provider, const char *id) {
    return is_of_provider(full, provider) && strcmp(full + strlen(provider) + 1, id) == 0;
}

static int is_listed_in_full(const char *full, const char *provider, const char *id) {
    return is_of_provider(full, provider) && strcmp(full, id) == 0;
}

static int is_of_that_provider(const char *full, const char *provider, const char *id) {
    (void)id;
    return is_of_provider(full, provider);
}

static int is_of_that_provider_in_another_case(const char *full, const char *provider, const char *id) {
    (void)id;
    return is_of_provider_in_another_case(full, provider);
}

const cJSON *listed_model(const cJSON *listing, const char *full) {
    const cJSON *by_id = entry_that(listing, full, is_listed_by_id);
    return by_id != NULL ? by_id : entry_that(listing, full, is_listed_in_full);
}

int has_provider_listed(const cJSON *listing, const char *full) {
    return entry_that(listing, full, is_of_that_provider) != NULL;
}

const char *listed_in_another_case(const cJSON *listing, const char *full) {
    return has_provider_listed(listing, full) ? NULL
                                              : json_text(entry_that(listing, full, is_of_that_provider_in_another_case), "provider");
}
