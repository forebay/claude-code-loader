#include "hook_limit.h"

#include "now.h"
#include "thread.h"

#if !defined(_WIN32)
#include <unistd.h>
#endif

/** @implNote Runs no handler of the process's end, which could wait for the thread that hangs. */
static void end_process(void) {
#if defined(_WIN32)
    TerminateProcess(GetCurrentProcess(), 0);
#else
    _exit(0);
#endif
}

static void end_later(void *argument) {
    const int *milliseconds = argument;
    wait_milliseconds(*milliseconds);
    end_process();
}

void end_silently_after(int milliseconds) {
    static runtime_thread watch;
    static int limit;
    limit = milliseconds;
    runtime_thread_start(&watch, end_later, &limit);
}
