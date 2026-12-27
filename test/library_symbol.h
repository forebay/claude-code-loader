#ifndef LIBRARY_SYMBOL_H
#define LIBRARY_SYMBOL_H

#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#include "check.h"

/** The table the library at path answers from its function `getter`, loaded until this process ends; NULL for none. */
static inline const void *table_of_library(const char *path, const char *getter) {
#if defined(_WIN32)
    HMODULE library = LoadLibraryA(path);
    void *found = library == NULL ? NULL : (void *)(uintptr_t)GetProcAddress(library, getter);
#else
    void *library = dlopen(path, RTLD_NOW);
    void *found = library == NULL ? NULL : dlsym(library, getter);
#endif
    const void *(*answer)(void) = NULL;
    memcpy(&answer, &found, sizeof answer);
    CHECK(answer != NULL);
    return answer == NULL ? NULL : answer();
}

#endif
