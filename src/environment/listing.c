#include "environment/listing.h"

#include <string.h>

#include "claude.h"
#include "download/fetch.h"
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

const cJSON *listed_model(const cJSON *listing, const char *id) {
    const cJSON *model;
    cJSON_ArrayForEach(model, cJSON_GetObjectItemCaseSensitive(listing, "data")) {
        const char *listed = json_text(model, "id");
        if (listed != NULL && strcmp(listed, id) == 0) {
            return model;
        }
    }
    return NULL;
}
