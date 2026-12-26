#include "folder.h"

#include "spisor/allocation.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

int is_folder(const char *path, int *out_of_memory) {
    int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
    wchar_t *wide = length <= 0 ? NULL : spisor_memory_allocate_zeroed((size_t)length, sizeof *wide);
    *out_of_memory = length > 0 && wide == NULL;
    if (wide == NULL) {
        return 0;
    }
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, length);
    DWORD attributes = GetFileAttributesW(wide);
    spisor_memory_release(wide);
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

#else
#include <sys/stat.h>

int is_folder(const char *path, int *out_of_memory) {
    struct stat found;
    *out_of_memory = 0;
    return stat(path, &found) == 0 && S_ISDIR(found.st_mode);
}

#endif
