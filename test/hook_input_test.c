#include <string.h>

#include "check.h"
#include "hook_input.h"
#include "now.h"
#include "spisor/allocation.h"

#if defined(_WIN32)
#include <windows.h>
#else
#include <unistd.h>
#endif

/** @file What a hook reads of its standard input, which Claude Code may leave open. */

#if defined(_WIN32)

typedef HANDLE pipe_end;

static pipe_end new_input(void) {
    HANDLE reading;
    HANDLE writing;
    CHECK(CreatePipe(&reading, &writing, NULL, 0));
    CHECK(SetStdHandle(STD_INPUT_HANDLE, reading));
    return writing;
}

static void write_to(pipe_end end, const char *text) {
    DWORD written = 0;
    CHECK(WriteFile(end, text, (DWORD)strlen(text), &written, NULL) && written == strlen(text));
}

static void close_end(pipe_end end) {
    CloseHandle(end);
}

#else

typedef int pipe_end;

static pipe_end new_input(void) {
    int ends[2];
    CHECK(pipe(ends) == 0);
    CHECK(dup2(ends[0], STDIN_FILENO) == STDIN_FILENO);
    close(ends[0]);
    return ends[1];
}

static void write_to(pipe_end end, const char *text) {
    CHECK(write(end, text, strlen(text)) == (ssize_t)strlen(text));
}

static void close_end(pipe_end end) {
    close(end);
}

#endif

static void expect_input(int milliseconds, const char *expected, int64_t least, int64_t most, const char *label) {
    int64_t before = now_milliseconds();
    char *text = hook_input(milliseconds);
    int64_t took = now_milliseconds() - before;
    check_text(text, expected, label);
    CHECK(took >= least && took <= most);
    spisor_memory_release(text);
}

int main(void) {
    pipe_end end = new_input();
    write_to(end, "{\"a\":");
    write_to(end, "1}\n");
    close_end(end);
    expect_input(20000, "{\"a\":1}\n", 0, 10000, "an input that ends");
    end = new_input();
    write_to(end, "{\"a\":1}");
    expect_input(300, "{\"a\":1}", 250, 5000, "one left open");
    expect_input(300, "", 250, 5000, "nothing at all");
    close_end(end);
    return check_summary("hook_input_test");
}
