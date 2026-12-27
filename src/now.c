#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include "now.h"

#include <time.h>

#if defined(_WIN32)
#include <windows.h>
#endif

int64_t now_milliseconds(void) {
    struct timespec now;
    timespec_get(&now, TIME_UTC);
    return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

void wait_milliseconds(int milliseconds) {
#if defined(_WIN32)
    Sleep((DWORD)milliseconds);
#else
    struct timespec left = {milliseconds / 1000, (long)(milliseconds % 1000) * 1000000};
    nanosleep(&left, NULL);
#endif
}
