#ifndef HELD_FILE_H
#define HELD_FILE_H

/** @file A file that is there and nobody may read, as while a backup or a virus scanner has it open on Windows. */

#include "check.h"
#include "now.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

#define HELD_FOR_A_MOMENT_MILLISECONDS 300

typedef struct held_file {
    const char *path;
#if defined(_WIN32)
    HANDLE file;
    HANDLE thread;
#endif
} held_file;

/** Whether path is held from now on; not for a user who may read everything, as root. */
static inline int hold_file(held_file *held, const char *path) {
    held->path = path;
#if defined(_WIN32)
    held->file = CreateFileA(path, GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    CHECK(held->file != INVALID_HANDLE_VALUE);
    return 1;
#else
    CHECK(chmod(path, 0) == 0);
    return geteuid() != 0;
#endif
}

static inline void let_go(const held_file *held) {
#if defined(_WIN32)
    CHECK(CloseHandle(held->file));
#else
    CHECK(chmod(held->path, 0600) == 0);
#endif
}

#if defined(_WIN32)
static inline DWORD WINAPI let_go_after_a_moment(void *held) {
    wait_milliseconds(HELD_FOR_A_MOMENT_MILLISECONDS);
    let_go(held);
    return 0;
}
#endif

/** Lets held go in a moment, for await_letting_go; at once but on Windows, where alone another program can hold a file. */
static inline void let_go_soon(held_file *held) {
#if defined(_WIN32)
    held->thread = CreateThread(NULL, 0, let_go_after_a_moment, held, 0, NULL);
    CHECK(held->thread != NULL);
#else
    let_go(held);
#endif
}

static inline void await_letting_go(const held_file *held) {
#if defined(_WIN32)
    CHECK(WaitForSingleObject(held->thread, INFINITE) == WAIT_OBJECT_0);
    CHECK(CloseHandle(held->thread));
#else
    (void)held;
#endif
}

#endif
