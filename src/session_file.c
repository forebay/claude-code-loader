#include "session_file.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "background_jobs.h"
#include "cli/refusal.h"
#include "directory_tree.h"
#include "folder_names.h"
#include "loader_id.h"
#include "nothing_started.h"
#include "random_value.h"
#include "spisor/allocation.h"
#include "spisor/file.h"
#include "spisor/lock.h"
#include "spisor/path.h"
#include "system.h"
#include "text.h"

/** Held by whoever writes or removes a file, so that nobody takes one that is being made for one left behind. */
#define FOLDER_LOCK ".lock"
#define LOCK_ENDING ".lock"
#define FILE_ENDING ".json"
/** Beside the file, the folder of the background sessions that may name it. */
#define JOBS_ENDING ".jobs"
#define NAME_SIZE 33

char *session_files_folder(const char *state) {
    const char *segments[] = {state, "entries", LOADER_ID, "sessions"};
    return spisor_path_join(IS_WINDOWS, segments, sizeof segments / sizeof *segments);
}

struct session_file {
    char *folder;
    char name[NAME_SIZE];
    char *path;
    char *lock_path;
    spisor_lock *lock;
};

static char *path_in(const char *folder, const char *name, const char *ending) {
    const char *segments[2] = {folder, name};
    char *path = spisor_path_join(IS_WINDOWS, segments, 2);
    const char *parts[2] = {path, ending};
    char *whole = path == NULL ? NULL : joined_text(parts, 2);
    spisor_memory_release(path);
    return whole;
}

/** Whether a background session names the file called stem in folder; 1 as well when that cannot be told. */
static int is_named(const char *folder, const char *stem) {
    size_t length = 0;
    spisor_read_outcome outcome = SPISOR_READ_FAILED;
    char *jobs_path = path_in(folder, stem, JOBS_ENDING);
    char *jobs = jobs_path == NULL ? NULL : (char *)spisor_read_file_reporting(jobs_path, &length, &outcome);
    int is_missing = jobs_path != NULL && jobs == NULL && spisor_probe_file(jobs_path) == SPISOR_FILE_MISSING;
    int is_held = jobs == NULL ? !is_missing : is_named_by_job(jobs, stem);
    spisor_memory_release(jobs);
    spisor_memory_release(jobs_path);
    return is_held;
}

/** Removes the file called name in folder, and its lock, unless the process that wrote it lives or a session names it. */
static void remove_left_file(const char *folder, const char *name) {
    char stem[NAME_SIZE];
    snprintf(stem, sizeof stem, "%.*s", (int)strcspn(name, "."), name);
    char *path = path_in(folder, name, "");
    char *lock_path = path_in(folder, stem, LOCK_ENDING);
    spisor_lock *lock = NULL;
    int is_left = path != NULL && lock_path != NULL && stem[0] != '\0' && spisor_try_lock_file(lock_path, &lock) == SPISOR_OK;
    if (is_left && strcmp(path, lock_path) != 0 && !is_named(folder, stem)) {
        (void)runtime_remove_file_entry(path);
    }
    spisor_unlock(lock);
    if (is_left) {
        (void)runtime_remove_file_entry(lock_path);
    }
    spisor_memory_release(lock_path);
    spisor_memory_release(path);
}

/** @implNote What cannot be removed is left to the next start, since it keeps nobody from starting. */
static void remove_left_files(const char *folder) {
    folder_names_state state;
    cJSON *names = folder_names(folder, &state);
    const cJSON *name;
    cJSON_ArrayForEach(name, names) {
        remove_left_file(folder, name->valuestring);
    }
    cJSON_Delete(names);
}

static int draw_name(char name[NAME_SIZE]) {
    uint64_t halves[2];
    int is_drawn = runtime_random_64(&halves[0]) && runtime_random_64(&halves[1]);
    if (is_drawn) {
        snprintf(name, NAME_SIZE, "%016" PRIx64 "%016" PRIx64, halves[0], halves[1]);
    }
    return is_drawn;
}

static cJSON *unwritten_refusal(const char *folder) {
    const char *message[] = {"the settings of this session cannot be written to ", folder, NOTHING_STARTED};
    const char *fix[] = {"make ", folder, " a folder you may write to, with room on its disk, then start again"};
    char *way_out = joined_text(fix, sizeof fix / sizeof *fix);
    cJSON *refusal = way_out == NULL ? NULL : cli_refusal(message, sizeof message / sizeof *message, way_out);
    spisor_memory_release(way_out);
    return refusal;
}

static spisor_status write_jobs(const session_file *file, const char *jobs) {
    char *path = path_in(file->folder, file->name, JOBS_ENDING);
    spisor_status status = path == NULL ? SPISOR_OUT_OF_MEMORY : spisor_replace_private_file(path, (const uint8_t *)jobs, strlen(jobs));
    spisor_memory_release(path);
    return status;
}

/** Writes text to a new file of folder; SPISOR_OK, or why not. */
static spisor_status write_new(session_file *file, const char *folder, const char *jobs, const char *text) {
    if (!draw_name(file->name)) {
        return SPISOR_REFUSED;
    }
    file->folder = spisor_memory_duplicate_text(folder);
    file->path = path_in(folder, file->name, FILE_ENDING);
    file->lock_path = path_in(folder, file->name, LOCK_ENDING);
    if (file->folder == NULL || file->path == NULL || file->lock_path == NULL) {
        return SPISOR_OUT_OF_MEMORY;
    }
    spisor_status status = spisor_lock_file(file->lock_path, &file->lock);
    if (status == SPISOR_OK && jobs != NULL) {
        status = write_jobs(file, jobs);
    }
    return status == SPISOR_OK ? spisor_replace_private_file(file->path, (const uint8_t *)text, strlen(text)) : status;
}

static spisor_status write_alone(session_file *file, const char *folder, const char *jobs, const char *text) {
    spisor_lock *lock = NULL;
    char *lock_path = path_in(folder, FOLDER_LOCK, "");
    spisor_status status = lock_path == NULL ? SPISOR_OUT_OF_MEMORY : spisor_make_directories(folder);
    status = status == SPISOR_OK ? spisor_lock_file(lock_path, &lock) : status;
    if (status == SPISOR_OK) {
        remove_left_files(folder);
        status = write_new(file, folder, jobs, text);
    }
    spisor_unlock(lock);
    spisor_memory_release(lock_path);
    return status;
}

session_file *session_file_write(const char *folder, const char *jobs, const char *text, cJSON **refusal) {
    session_file *file = spisor_memory_allocate(sizeof *file);
    *refusal = NULL;
    if (file == NULL) {
        return NULL;
    }
    *file = (session_file){.folder = NULL};
    spisor_status status = write_alone(file, folder, jobs, text);
    if (status == SPISOR_OK) {
        return file;
    }
    *refusal = status == SPISOR_OUT_OF_MEMORY ? NULL : unwritten_refusal(folder);
    session_file_end(file);
    return NULL;
}

const char *session_file_path(const session_file *file) {
    return file->path;
}

/** Removes the file and what stands beside it but its lock. */
static void remove_settings_file(const session_file *file) {
    char *jobs_path = path_in(file->folder, file->name, JOBS_ENDING);
    (void)runtime_remove_file_entry(file->path);
    if (jobs_path != NULL) {
        (void)runtime_remove_file_entry(jobs_path);
    }
    spisor_memory_release(jobs_path);
}

int session_file_end(session_file *file) {
    if (file == NULL) {
        return 0;
    }
    int is_kept = file->lock != NULL && is_named(file->folder, file->name);
    if (file->lock != NULL) {
        if (!is_kept) {
            remove_settings_file(file);
        }
        spisor_unlock(file->lock);
        (void)runtime_remove_file_entry(file->lock_path);
    }
    spisor_memory_release(file->folder);
    spisor_memory_release(file->lock_path);
    spisor_memory_release(file->path);
    spisor_memory_release(file);
    return is_kept;
}

/** Whether the process that wrote the file called stem in folder has ended. */
static int is_left(const char *folder, const char *stem) {
    char *lock_path = path_in(folder, stem, LOCK_ENDING);
    int is_gone = lock_path != NULL && spisor_probe_file(lock_path) == SPISOR_FILE_MISSING;
    spisor_lock *lock = NULL;
    int is_free = lock_path != NULL && !is_gone && spisor_try_lock_file(lock_path, &lock) == SPISOR_OK;
    spisor_unlock(lock);
    spisor_memory_release(lock_path);
    return is_gone || is_free;
}

int names_left_session_file(const char *folder, const char *text) {
    folder_names_state state;
    cJSON *names = folder_names(folder, &state);
    int is_named_so = 0;
    const cJSON *name;
    cJSON_ArrayForEach(name, names) {
        char stem[NAME_SIZE];
        snprintf(stem, sizeof stem, "%.*s", (int)strcspn(name->valuestring, "."), name->valuestring);
        is_named_so = is_named_so || (stem[0] != '\0' && strstr(text, stem) != NULL && is_left(folder, stem));
    }
    cJSON_Delete(names);
    return is_named_so;
}
