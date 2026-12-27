#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "current_folder.h"

#include "cli/refusal.h"
#include "nothing_started.h"
#include "spisor/allocation.h"

static cJSON *gone_refusal(void) {
    static const char *const GONE = "the folder you are in is gone or may not be read" NOTHING_STARTED;
    return cli_refusal(&GONE, 1, "go into another folder and start again");
}

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static char *utf8_of(const wchar_t *text) {
    int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, NULL, 0, NULL, NULL);
    char *utf8 = size <= 0 ? NULL : spisor_memory_allocate((size_t)size);
    if (utf8 != NULL) {
        (void)WideCharToMultiByte(CP_UTF8, 0, text, -1, utf8, size, NULL, NULL);
    }
    return utf8;
}

char *current_folder(cJSON **refusal) {
    DWORD size = GetCurrentDirectoryW(0, NULL);
    *refusal = size == 0 ? gone_refusal() : NULL;
    wchar_t *wide = size == 0 ? NULL : spisor_memory_allocate(size * sizeof *wide);
    DWORD length = wide == NULL ? 0 : GetCurrentDirectoryW(size, wide);
    char *folder = length == 0 || length >= size ? NULL : utf8_of(wide);
    spisor_memory_release(wide);
    return folder;
}

#else

#include <errno.h>
#include <unistd.h>

#define FIRST_SIZE 1024

char *current_folder(cJSON **refusal) {
    *refusal = NULL;
    for (size_t size = FIRST_SIZE;; size *= 2) {
        char *folder = spisor_memory_allocate(size);
        if (folder == NULL || getcwd(folder, size) != NULL) {
            return folder;
        }
        int is_too_short = errno == ERANGE;
        spisor_memory_release(folder);
        if (!is_too_short) {
            *refusal = gone_refusal();
            return NULL;
        }
    }
}

#endif
