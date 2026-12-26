#include "folder_names.h"

#include <errno.h>
#include <string.h>

#include "spisor/allocation.h"
#include "text.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dirent.h>
#include <unistd.h>
#include <sys/stat.h>
#endif

/** Adds name before the first one that sorts after it; 0 when memory runs out. */
static int add_name(cJSON *names, const char *name) {
    cJSON *item = cJSON_CreateString(name);
    int at = 0;
    const cJSON *other;
    cJSON_ArrayForEach(other, names) {
        at += strcmp(other->valuestring, name) < 0;
    }
    if (item != NULL && cJSON_InsertItemInArray(names, at, item)) {
        return 1;
    }
    cJSON_Delete(item);
    return 0;
}

#if defined(_WIN32)

/** path with ending behind it for the system, freed; NULL when memory runs out. */
static wchar_t *wide_path(const char *path, const wchar_t *ending) {
    int size = MultiByteToWideChar(CP_UTF8, 0, path, -1, NULL, 0);
    size_t ending_size = wcslen(ending) + 1;
    wchar_t *wide = size <= 0 ? NULL : spisor_memory_allocate(((size_t)size + ending_size) * sizeof *wide);
    if (wide != NULL) {
        (void)MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, size);
        memcpy(wide + size - 1, ending, ending_size * sizeof *wide);
    }
    return wide;
}

int is_folder(const char *path, int *is_out_of_memory) {
    wchar_t *wide = wide_path(path, L"");
    DWORD attributes = wide == NULL ? INVALID_FILE_ATTRIBUTES : GetFileAttributesW(wide);
    *is_out_of_memory = wide == NULL;
    spisor_memory_release(wide);
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

void remove_file(const char *path) {
    wchar_t *wide = wide_path(path, L"");
    if (wide != NULL) {
        (void)DeleteFileW(wide);
    }
    spisor_memory_release(wide);
}

static int add_wide_name(cJSON *names, const wchar_t *wide) {
    char name[MAX_PATH * 3 + 1];
    return WideCharToMultiByte(CP_UTF8, 0, wide, -1, name, sizeof name, NULL, NULL) > 0 && add_name(names, name);
}

static folder_names_state read_names(const char *path, cJSON *names) {
    WIN32_FIND_DATAW found;
    wchar_t *pattern = wide_path(path, L"\\*");
    HANDLE search = pattern == NULL ? INVALID_HANDLE_VALUE : FindFirstFileW(pattern, &found);
    DWORD error = GetLastError();
    int is_added = 1;
    if (pattern == NULL) {
        return FOLDER_NAMES_OUT_OF_MEMORY;
    }
    spisor_memory_release(pattern);
    if (search == INVALID_HANDLE_VALUE) {
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? FOLDER_NAMES_READ : FOLDER_NAMES_UNREADABLE;
    }
    do {
        is_added = add_wide_name(names, found.cFileName);
    } while (is_added && FindNextFileW(search, &found));
    error = GetLastError();
    FindClose(search);
    return !is_added ? FOLDER_NAMES_OUT_OF_MEMORY : error == ERROR_NO_MORE_FILES ? FOLDER_NAMES_READ : FOLDER_NAMES_UNREADABLE;
}

#else

void remove_file(const char *path) {
    (void)unlink(path);
}

int is_folder(const char *path, int *is_out_of_memory) {
    struct stat found;
    *is_out_of_memory = 0;
    return stat(path, &found) == 0 && S_ISDIR(found.st_mode);
}

static folder_names_state read_names(const char *path, cJSON *names) {
    DIR *folder = opendir(path);
    int is_added = 1;
    if (folder == NULL) {
        return errno == ENOENT || errno == ENOTDIR ? FOLDER_NAMES_READ
               : errno == ENOMEM                   ? FOLDER_NAMES_OUT_OF_MEMORY
                                                   : FOLDER_NAMES_UNREADABLE;
    }
    errno = 0;
    for (struct dirent *entry = readdir(folder); is_added && entry != NULL; entry = readdir(folder)) {
        is_added = add_name(names, entry->d_name);
        errno = 0;
    }
    int is_whole = errno == 0;
    closedir(folder);
    return !is_added ? FOLDER_NAMES_OUT_OF_MEMORY : is_whole ? FOLDER_NAMES_READ : FOLDER_NAMES_UNREADABLE;
}

#endif

cJSON *folder_names(const char *path, folder_names_state *state) {
    cJSON *names = cJSON_CreateArray();
    *state = names == NULL ? FOLDER_NAMES_OUT_OF_MEMORY : read_names(path, names);
    if (*state == FOLDER_NAMES_READ) {
        return names;
    }
    cJSON_Delete(names);
    return NULL;
}
