#if !defined(_WIN32)
#define _XOPEN_SOURCE 700
#endif

#include "real_folder.h"

#include <string.h>

#include "path_in.h"
#include "spisor/allocation.h"
#include "spisor/file.h"

#if defined(_WIN32)
#include <windows.h>
#else
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#endif

#if defined(_WIN32)

#define DEVICE_PREFIX L"\\\\?\\"
#define SHARE_PREFIX L"\\\\?\\UNC\\"

static wchar_t *wide_of(const char *path) {
    int size = MultiByteToWideChar(CP_UTF8, 0, path, -1, NULL, 0);
    wchar_t *wide = size <= 0 ? NULL : spisor_memory_allocate((size_t)size * sizeof *wide);
    if (wide != NULL) {
        (void)MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, size);
    }
    return wide;
}

static char *narrow_of(const wchar_t *wide) {
    int size = WideCharToMultiByte(CP_UTF8, 0, wide, -1, NULL, 0, NULL, NULL);
    char *path = size <= 0 ? NULL : spisor_memory_allocate((size_t)size);
    if (path != NULL) {
        (void)WideCharToMultiByte(CP_UTF8, 0, wide, -1, path, size, NULL, NULL);
    }
    return path;
}

/** wide, a path as the system names a file by its handle, as anyone writes it; changes wide. */
static const wchar_t *without_device_prefix(wchar_t *wide) {
    size_t share = wcslen(SHARE_PREFIX);
    if (wcsncmp(wide, SHARE_PREFIX, share) == 0) {
        wide[share - 2] = L'\\';
        return wide + share - 2;
    }
    return wcsncmp(wide, DEVICE_PREFIX, wcslen(DEVICE_PREFIX)) == 0 ? wide + wcslen(DEVICE_PREFIX) : wide;
}

/**
 * The path of what handle, opened at path, is, freed, NULL when memory runs out; a copy of path where the system has none.
 *
 * @implNote It has none for a volume without a letter or a folder, nor for what some file systems hold.
 */
static char *path_of_handle(HANDLE handle, const char *path) {
    DWORD size = GetFinalPathNameByHandleW(handle, NULL, 0, FILE_NAME_NORMALIZED);
    if (size == 0) {
        return spisor_memory_duplicate_text(path);
    }
    wchar_t *wide = spisor_memory_allocate(((size_t)size + 1) * sizeof *wide);
    if (wide == NULL) {
        return NULL;
    }
    DWORD length = GetFinalPathNameByHandleW(handle, wide, size + 1, FILE_NAME_NORMALIZED);
    int is_told = length > 0 && length <= size;
    char *told = is_told ? narrow_of(without_device_prefix(wide)) : spisor_memory_duplicate_text(path);
    spisor_memory_release(wide);
    return told;
}

/** Where the link at path leads, freed; a copy of path where it leads nowhere or to what has no path, NULL when memory runs out. */
static char *target_of(const char *path) {
    wchar_t *wide = wide_of(path);
    if (wide == NULL) {
        return NULL;
    }
    HANDLE handle = CreateFileW(wide, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
                                FILE_FLAG_BACKUP_SEMANTICS, NULL);
    spisor_memory_release(wide);
    if (handle == INVALID_HANDLE_VALUE) {
        return spisor_memory_duplicate_text(path);
    }
    char *target = path_of_handle(handle, path);
    CloseHandle(handle);
    return target;
}

/** The length of the longest start of path, a drive's folder or longer, that is a link, 0 for none. */
static size_t link_length(char *path, int *is_out_of_memory) {
    size_t length = strlen(path);
    while (length > 0 && path[length - 1] != ':' && !*is_out_of_memory) {
        char behind = path[length];
        path[length] = '\0';
        int is_link = spisor_is_link(path, is_out_of_memory);
        path[length] = behind;
        if (is_link) {
            return length;
        }
        do {
            length--;
        } while (length > 0 && path[length] != '\\');
    }
    return 0;
}

char *real_folder(const char *path) {
    int is_out_of_memory = 0;
    char *whole = path_in(path, ".");
    size_t length = whole == NULL ? 0 : link_length(whole, &is_out_of_memory);
    if (length == 0 && !is_out_of_memory) {
        return whole;
    }
    char *rest = is_out_of_memory ? NULL : spisor_memory_duplicate_text(whole[length] == '\0' ? "." : whole + length + 1);
    char *target = NULL;
    if (rest != NULL) {
        whole[length] = '\0';
        target = target_of(whole);
    }
    char *real = target == NULL ? NULL : path_in(target, rest);
    spisor_memory_release(target);
    spisor_memory_release(rest);
    spisor_memory_release(whole);
    return real;
}

#else

char *real_folder(const char *path) {
    char resolved[PATH_MAX];
    if (realpath(path, resolved) == NULL) {
        return errno == ENOMEM ? NULL : path_in(path, ".");
    }
    return spisor_memory_duplicate_text(resolved);
}

#endif
