#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "process_environment.h"
#include "stand_in_signals.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "cli/arguments.h"
#else
#include <unistd.h>
#endif

/**
 * @file
 * Stands in for Claude Code: writes {pid, arguments, environment} to `claude.json`, stays while `claude.running` is there,
 * notes a Ctrl+C in `claude.interrupted` and goes on, as Claude Code does, and exits with the code in `claude.exit`.
 */

#if defined(_WIN32)

static BOOL WINAPI note_interrupt(DWORD event) {
    (void)event;
    signal_text("claude.interrupted", "");
    return TRUE;
}

static double own_id(void) {
    SetConsoleCtrlHandler(note_interrupt, TRUE);
    return (double)GetCurrentProcessId();
}

#else

static double own_id(void) {
    return (double)getpid();
}

#endif

static void record_start(int count, char **arguments) {
    cJSON *started = cJSON_CreateObject();
    cJSON_AddNumberToObject(started, "pid", own_id());
    cJSON *handed = cJSON_AddArrayToObject(started, "arguments");
    for (int index = 1; index < count; index++) {
        cJSON_AddItemToArray(handed, cJSON_CreateString(arguments[index]));
    }
    cJSON_AddItemToObject(started, "environment", spisor_process_environment());
    char *text = cJSON_PrintUnformatted(started);
    signal_text("claude.json", text);
    cJSON_free(text);
    cJSON_Delete(started);
}

static int run(int count, char **arguments) {
    record_start(count, arguments);
    (void)hold_while_signalled("claude.running", NULL, NULL);
    cJSON *code = signalled_json("claude.exit");
    int exit_code = code == NULL ? 0 : code->valueint;
    cJSON_Delete(code);
    return exit_code;
}

#if defined(_WIN32)

int wmain(int count, wchar_t **wide) {
    char **arguments = cli_utf8_arguments(count, wide);
    int code = arguments == NULL ? 99 : run(count, arguments);
    cli_free_arguments(arguments, count);
    return code;
}

#else

int main(int count, char **arguments) {
    return run(count, arguments);
}

#endif
