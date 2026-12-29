#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "plain_file.h"

#include "spisor/allocation.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#if defined(_WIN32)

typedef HANDLE plain_file;

/** Opens the file at path without a wait, its size in *size. */
static plain_file_state open_plain(const char *path, plain_file *file, uint64_t *size) {
    LARGE_INTEGER found = {0};
    int length = MultiByteToWideChar(CP_UTF8, 0, path, -1, NULL, 0);
    wchar_t *wide = length <= 0 ? NULL : spisor_memory_allocate((size_t)length * sizeof *wide);
    if (wide == NULL) {
        return length <= 0 ? PLAIN_FILE_PASSED_OVER : PLAIN_FILE_OUT_OF_MEMORY;
    }
    (void)MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, length);
    *file = CreateFileW(wide, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
                        FILE_ATTRIBUTE_NORMAL, NULL);
    spisor_memory_release(wide);
    if (*file == INVALID_HANDLE_VALUE) {
        return PLAIN_FILE_PASSED_OVER;
    }
    if (GetFileType(*file) != FILE_TYPE_DISK || !GetFileSizeEx(*file, &found)) {
        CloseHandle(*file);
        return PLAIN_FILE_PASSED_OVER;
    }
    *size = (uint64_t)found.QuadPart;
    return PLAIN_FILE_READ;
}

/** How many bytes were read, none at the end and -1 when it failed. */
static int64_t read_some(plain_file file, uint8_t *bytes, size_t room) {
    DWORD count = 0;
    return ReadFile(file, bytes, (DWORD)room, &count, NULL) ? (int64_t)count : -1;
}

static void close_plain(plain_file file) {
    CloseHandle(file);
}

#else

typedef int plain_file;

/** @implNote O_NONBLOCK, since opening a pipe nobody writes to waits for a writer otherwise. */
static plain_file_state open_plain(const char *path, plain_file *file, uint64_t *size) {
    struct stat found;
    *file = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (*file < 0) {
        return PLAIN_FILE_PASSED_OVER;
    }
    if (fstat(*file, &found) != 0 || !S_ISREG(found.st_mode)) {
        close(*file);
        return PLAIN_FILE_PASSED_OVER;
    }
    *size = (uint64_t)found.st_size;
    return PLAIN_FILE_READ;
}

static int64_t read_some(plain_file file, uint8_t *bytes, size_t room) {
    ssize_t count;
    do {
        count = read(file, bytes, room);
    } while (count < 0 && errno == EINTR);
    return count;
}

static void close_plain(plain_file file) {
    close(file);
}

#endif

/** Fills bytes from file up to size, how many there were in *length; 0 when it cannot be read. */
static int read_whole(plain_file file, uint8_t *bytes, size_t size, size_t *length) {
    int64_t count = 1;
    for (*length = 0; *length < size && count > 0; *length += count > 0 ? (size_t)count : 0) {
        count = read_some(file, bytes + *length, size - *length);
    }
    return count >= 0;
}

uint8_t *read_plain_file(const char *path, size_t most, size_t *length, plain_file_state *state) {
    plain_file file;
    uint64_t size = 0;
    *state = open_plain(path, &file, &size);
    if (*state != PLAIN_FILE_READ) {
        return NULL;
    }
    uint8_t *bytes = size > most ? NULL : spisor_memory_allocate((size_t)size + 1);
    if (bytes == NULL) {
        *state = size > most ? PLAIN_FILE_TOO_LARGE : PLAIN_FILE_OUT_OF_MEMORY;
    } else if (!read_whole(file, bytes, (size_t)size, length)) {
        *state = PLAIN_FILE_PASSED_OVER;
        spisor_memory_release(bytes);
        bytes = NULL;
    }
    close_plain(file);
    return bytes;
}
