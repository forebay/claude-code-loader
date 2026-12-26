#include "hook_input.h"

#include <stddef.h>
#include <stdint.h>

#include "now.h"
#include "spisor/allocation.h"

#if defined(_WIN32)
#include <windows.h>
#else
#include <errno.h>
#include <poll.h>
#include <unistd.h>
#endif

#define MOST_BYTES ((size_t)256 * 1024)
#define PAUSE_MILLISECONDS 5

typedef enum input_state { INPUT_CAME, INPUT_NOT_YET, INPUT_ENDED } input_state;

#if defined(_WIN32)

static int is_readable(void) {
    DWORD kind = GetFileType(GetStdHandle(STD_INPUT_HANDLE));
    return kind == FILE_TYPE_PIPE || kind == FILE_TYPE_DISK;
}

/** Reads what is there now into buffer, *length bytes of it, without waiting for more. */
static input_state read_some(char *buffer, size_t room, size_t *length, int milliseconds) {
    HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    DWORD ready = (DWORD)room;
    DWORD came = 0;
    if (GetFileType(input) == FILE_TYPE_PIPE && !PeekNamedPipe(input, NULL, 0, NULL, &ready, NULL)) {
        return INPUT_ENDED;
    }
    if (ready == 0) {
        wait_milliseconds(milliseconds);
        return INPUT_NOT_YET;
    }
    ready = ready < room ? ready : (DWORD)room;
    int is_read = ReadFile(input, buffer, ready, &came, NULL);
    *length = came;
    return is_read && came > 0 ? INPUT_CAME : INPUT_ENDED;
}

#else

static int is_readable(void) {
    return !isatty(STDIN_FILENO);
}

static input_state read_some(char *buffer, size_t room, size_t *length, int milliseconds) {
    struct pollfd input = {STDIN_FILENO, POLLIN, 0};
    int ready = poll(&input, 1, milliseconds);
    if (ready == 0 || (ready < 0 && errno == EINTR)) {
        return INPUT_NOT_YET;
    }
    ssize_t came = ready < 0 ? -1 : read(STDIN_FILENO, buffer, room);
    *length = came < 0 ? 0 : (size_t)came;
    return came > 0 ? INPUT_CAME : INPUT_ENDED;
}

#endif

char *hook_input(int milliseconds) {
    char *text = is_readable() ? spisor_memory_allocate(MOST_BYTES + 1) : NULL;
    size_t length = 0;
    int64_t due = now_milliseconds() + milliseconds;
    input_state state = text == NULL ? INPUT_ENDED : INPUT_NOT_YET;
    while (state != INPUT_ENDED && length < MOST_BYTES && now_milliseconds() < due) {
        size_t came = 0;
        state = read_some(text + length, MOST_BYTES - length, &came, PAUSE_MILLISECONDS);
        length += came;
    }
    if (text != NULL) {
        text[length] = '\0';
    }
    return text;
}
