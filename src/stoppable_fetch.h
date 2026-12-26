#ifndef STOPPABLE_FETCH_H
#define STOPPABLE_FETCH_H

#include "download/fetch.h"

/**
 * download_fetch_into_memory of request, whose `cancel` it sets, which ends as DOWNLOAD_CANCELLED soon after a stop is asked
 * for (cli/stops.h), and at once when one was before.
 */
void fetch_until_stopped(download_request *request, download_answer *answer);

#endif
