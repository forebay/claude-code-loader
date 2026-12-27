#include "background_jobs.h"

#include <ctype.h>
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

/** The text of the session of the folder called name, freed; NULL with *is_missing when it has none, else when it cannot be read. */
static char *read_job(const char *jobs, const char *name, int *is_missing) {
    const char *segments[3] = {jobs, name, CLAUDE_JOB_FILE};
    size_t length = 0;
    spisor_read_outcome outcome = SPISOR_READ_FAILED;
    char *path = spisor_path_join(IS_WINDOWS, segments, 3);
    char *state = path == NULL ? NULL : (char *)spisor_read_file_reporting(path, &length, &outcome);
    *is_missing = path != NULL && state == NULL && spisor_probe_file(path) == SPISOR_FILE_MISSING;
    spisor_memory_release(path);
    return state;
}

/** Whether the session of the folder called name holds text; 1 when its file is there and cannot be read. */
static int holds_job(const char *jobs, const char *name, const char *text) {
    int is_missing;
    char *state = read_job(jobs, name, &is_missing);
    int is_held = state == NULL ? !is_missing : strstr(state, text) != NULL;
    spisor_memory_release(state);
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

static int is_same_in_any_case(const char *one, const char *other) {
    while (*one != '\0' && tolower((unsigned char)*one) == tolower((unsigned char)*other)) {
        one++;
        other++;
    }
    return *one == *other;
}

static int is_called(const char *folder, const char *state, const char *called) {
    cJSON *job = cJSON_Parse(state);
    const char *name = json_text(job, "name");
    int is_it = strcmp(called, CLAUDE_EVERY_JOB_ARGUMENT) == 0 || (called[0] != '\0' && strncmp(folder, called, strlen(called)) == 0) ||
                (name != NULL && is_same_in_any_case(name, called));
    cJSON_Delete(job);
    return is_it;
}

cJSON *background_jobs_called(const char *jobs, const char *called) {
    folder_names_state read;
    cJSON *names = folder_names(jobs, &read);
    cJSON *found = cJSON_CreateArray();
    int are_added = found != NULL && read != FOLDER_NAMES_OUT_OF_MEMORY;
    const cJSON *name;
    cJSON_ArrayForEach(name, names) {
        int is_missing;
        char *state = read_job(jobs, name->valuestring, &is_missing);
        are_added = are_added && (state == NULL || !is_called(name->valuestring, state, called) || add_text_to(found, state));
        spisor_memory_release(state);
    }
    cJSON_Delete(names);
    if (are_added) {
        return found;
    }
    cJSON_Delete(found);
    return NULL;
}
