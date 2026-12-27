#include "background_jobs.h"

#include <string.h>

#include "claude.h"
#include "folder_names.h"
#include "program/environment.h"
#include "spisor/allocation.h"
#include "spisor/file.h"
#include "spisor/path.h"
#include "system.h"
#include "text.h"

int find_background_jobs(const cJSON *environment, char **folder) {
    const char *configured = filled_text(spisor_program_variable(environment, CLAUDE_HOME_VARIABLE));
    const char *segments[3] = {spisor_program_user_home(environment), CLAUDE_HOME_FOLDER, CLAUDE_JOBS_FOLDER};
    const char *chosen[2] = {configured, CLAUDE_JOBS_FOLDER};
    *folder = NULL;
    if (configured == NULL && segments[0] == NULL) {
        return 1;
    }
    *folder = configured != NULL ? spisor_path_join(IS_WINDOWS, chosen, 2) : spisor_path_join(IS_WINDOWS, segments, 3);
    return *folder != NULL;
}

/** Whether the session called name holds text; 1 when its file is there and cannot be read. */
static int holds_job(const char *jobs, const char *name, const char *text) {
    const char *segments[3] = {jobs, name, CLAUDE_JOB_FILE};
    size_t length = 0;
    spisor_read_outcome outcome = SPISOR_READ_FAILED;
    char *path = spisor_path_join(IS_WINDOWS, segments, 3);
    char *state = path == NULL ? NULL : (char *)spisor_read_file_reporting(path, &length, &outcome);
    int is_missing = path != NULL && state == NULL && spisor_probe_file(path) == SPISOR_FILE_MISSING;
    int is_held = state == NULL ? !is_missing : strstr(state, text) != NULL;
    spisor_memory_release(state);
    spisor_memory_release(path);
    return is_held;
}

int is_named_by_job(const char *jobs, const char *text) {
    folder_names_state state;
    cJSON *names = folder_names(jobs, &state);
    int is_named = names == NULL;
    const cJSON *name;
    cJSON_ArrayForEach(name, names) {
        is_named = is_named || holds_job(jobs, name->valuestring, text);
    }
    cJSON_Delete(names);
    return is_named;
}
