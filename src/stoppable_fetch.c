#include "stoppable_fetch.h"

#include "cli/stops.h"
#include "thread.h"

#define LOOK_MILLISECONDS 50

/** The transfer a thread of its own ends once a stop is asked for, since a signal's handler may end none. */
typedef struct stop_watch {
    download_cancel *cancel;
    spisor_mutex mutex;
    runtime_condition ended;
    int has_ended;
} stop_watch;

static void watch_for_stop(void *argument) {
    stop_watch *watch = argument;
    spisor_mutex_lock(&watch->mutex);
    while (!watch->has_ended && cli_stop_code() == 0) {
        runtime_condition_wait_for(&watch->ended, &watch->mutex, LOOK_MILLISECONDS);
    }
    spisor_mutex_unlock(&watch->mutex);
    if (cli_stop_code() != 0) {
        download_cancel_stop(watch->cancel);
    }
}

static void end_watch(stop_watch *watch, runtime_thread *thread) {
    spisor_mutex_lock(&watch->mutex);
    watch->has_ended = 1;
    runtime_condition_wake_all(&watch->ended);
    spisor_mutex_unlock(&watch->mutex);
    runtime_thread_join(thread);
}

void fetch_until_stopped(download_request *request, download_answer *answer) {
    stop_watch watch = {.cancel = download_cancel_create(), .mutex = SPISOR_MUTEX_INIT};
    runtime_thread thread;
    if (watch.cancel == NULL) {
        answer->outcome = DOWNLOAD_OUT_OF_MEMORY;
        return;
    }
    runtime_condition_init(&watch.ended);
    request->cancel = watch.cancel;
    int is_watched = runtime_thread_start(&thread, watch_for_stop, &watch);
    download_fetch_into_memory(request, answer);
    if (is_watched) {
        end_watch(&watch, &thread);
    }
    runtime_condition_destroy(&watch.ended);
    request->cancel = NULL;
    download_cancel_release(watch.cancel);
}
