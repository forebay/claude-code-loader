#ifndef ENVIRONMENT_LISTING_H
#define ENVIRONMENT_LISTING_H

#include "cJSON.h"

/**
 * The models the front door at address lists, as {data: [{id, ...}]}. NULL when it answers no 2xx with JSON
 * within deadline_milliseconds, or a stop is asked for meanwhile (cli/stops.h).
 *
 * @implNote The front door is asked, never a catalog or the stored map: only the providers it holds know their models,
 * and only its own routing knows which of them answers a tier. It waits for a provider still listing its models as long
 * as it does for any request.
 */
cJSON *front_door_listing(const char *address, unsigned deadline_milliseconds);

/** The model {id, ...} the same front door answers a request for the tier `name` with; NULL for none. */
cJSON *front_door_model(const char *address, const char *name, unsigned deadline_milliseconds);

/** The entry the listing holds for the model id, NULL for none or a NULL listing. */
const cJSON *listed_model(const cJSON *listing, const char *id);

#endif
