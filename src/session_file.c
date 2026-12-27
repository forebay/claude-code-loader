#include "session_file.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "cli/refusal.h"
#include "directory_tree.h"
#include "folder_names.h"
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
#define NAME_SIZE 33

struct session_file {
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

/** Removes the file called name in folder, and its lock, unless the process that wrote it lives. */
static void remove_left_file(const char *folder, const char *name) {
    char stem[NAME_SIZE];
    snprintf(stem, sizeof stem, "%.*s", (int)strcspn(name, "."), name);
    char *path = path_in(folder, name, "");
    char *lock_path = path_in(folder, stem, LOCK_ENDING);
    spisor_lock *lock = NULL;
    int is_left = path != NULL && lock_path != NULL && stem[0] != '\0' && spisor_try_lock_file(lock_path, &lock) == SPISOR_OK;
    if (is_left && strcmp(path, lock_path) != 0) {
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
    const char *message[] = {"the settings of this session cannot be written to ", folder, ", so nothing was started"};
    const char *fix[] = {"make ", folder, " a folder you may write to, with room on its disk, then start again"};
    char *way_out = joined_text(fix, sizeof fix / sizeof *fix);
    cJSON *refusal = way_out == NULL ? NULL : cli_refusal(message, sizeof message / sizeof *message, way_out);
    spisor_memory_release(way_out);
    return refusal;
}

/** Writes text to a new file of folder; SPISOR_OK, or why not. */
static spisor_status write_new(session_file *file, const char *folder, const char *text) {
    char name[NAME_SIZE];
    if (!draw_name(name)) {
        return SPISOR_REFUSED;
    }
    file->path = path_in(folder, name, FILE_ENDING);
    file->lock_path = path_in(folder, name, LOCK_ENDING);
    if (file->path == NULL || file->lock_path == NULL) {
        return SPISOR_OUT_OF_MEMORY;
    }
    spisor_status status = spisor_lock_file(file->lock_path, &file->lock);
    return status == SPISOR_OK ? spisor_replace_private_file(file->path, (const uint8_t *)text, strlen(text)) : status;
}

static spisor_status write_alone(session_file *file, const char *folder, const char *text) {
    spisor_lock *lock = NULL;
    char *lock_path = path_in(folder, FOLDER_LOCK, "");
    spisor_status status = lock_path == NULL ? SPISOR_OUT_OF_MEMORY : spisor_make_directories(folder);
    status = status == SPISOR_OK ? spisor_lock_file(lock_path, &lock) : status;
    if (status == SPISOR_OK) {
        remove_left_files(folder);
        status = write_new(file, folder, text);
    }
    spisor_unlock(lock);
    spisor_memory_release(lock_path);
    return status;
}

session_file *session_file_write(const char *folder, const char *text, cJSON **refusal) {
    session_file *file = spisor_memory_allocate(sizeof *file);
    *refusal = NULL;
    if (file == NULL) {
        return NULL;
    }
    *file = (session_file){NULL, NULL, NULL};
    spisor_status status = write_alone(file, folder, text);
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

void session_file_end(session_file *file) {
    if (file == NULL) {
        return;
    }
    if (file->lock != NULL) {
        (void)runtime_remove_file_entry(file->path);
        spisor_unlock(file->lock);
        (void)runtime_remove_file_entry(file->lock_path);
    }
    spisor_memory_release(file->lock_path);
    spisor_memory_release(file->path);
    spisor_memory_release(file);
}
