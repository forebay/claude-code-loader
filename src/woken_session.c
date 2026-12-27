#include "woken_session.h"

#include <string.h>

#include "background_jobs.h"
#include "claude.h"
#include "session_file.h"
#include "spisor/allocation.h"

static int wakes(const char *word) {
    static const char *const WAKING[] = CLAUDE_WAKING_WORDS;
    int is_waking = 0;
    for (size_t index = 0; index < sizeof WAKING / sizeof *WAKING; index++) {
        is_waking = is_waking || strcmp(WAKING[index], word) == 0;
    }
    return is_waking;
}

const char *told_of_woken_session(const cJSON *environment, const char *sessions, const char *const *arguments, size_t count) {
    char *jobs = NULL;
    int is_asked = count > 1 && wakes(arguments[0]) && find_background_jobs(environment, &jobs) && jobs != NULL;
    cJSON *called = is_asked ? background_jobs_called(jobs, arguments[1]) : NULL;
    int is_left = 0;
    const cJSON *job;
    cJSON_ArrayForEach(job, called) {
        is_left = is_left || names_left_session_file(sessions, job->valuestring);
    }
    cJSON_Delete(called);
    spisor_memory_release(jobs);
    return is_left ? "That session was started by cc, whose window is closed, so it cannot answer any more: end it with `claude stop`, "
                     "then `cc --resume` goes on with its conversation"
                   : NULL;
}
