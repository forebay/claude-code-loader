#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "process_environment.h"
#include "spisor/allocation.h"
#include "stand_in_signals.h"

#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "cli/arguments.h"
#else
#include <stdio.h>
#include <unistd.h>
#endif

/**
 * @file
 * Stands in for Claude Code: writes {pid, folder, arguments, environment, settings}, the last what `--settings` names, to `claude.json`, stays while `claude.running` is there,
 * tells in `claude.address` whom it would ask then, notes a Ctrl+C in `claude.interrupted` and goes on, as Claude Code does, and exits with the code in `claude.exit`.
 * Where `claude.installs` names a path it stands in for the vendor's installer, and puts itself there as Claude Code instead.
 */

#define FOLDER_SIZE 1024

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

static void own_folder(char *folder, int size) {
    wchar_t wide[FOLDER_SIZE];
    folder[0] = '\0';
    if (GetCurrentDirectoryW(FOLDER_SIZE, wide) != 0) {
        (void)WideCharToMultiByte(CP_UTF8, 0, wide, -1, folder, size, NULL, NULL);
    }
}

static void copy_itself(const char *target) {
    wchar_t own[FOLDER_SIZE];
    wchar_t wide[FOLDER_SIZE];
    if (GetModuleFileNameW(NULL, own, FOLDER_SIZE) != 0 && MultiByteToWideChar(CP_UTF8, 0, target, -1, wide, FOLDER_SIZE) != 0) {
        (void)CopyFileW(own, wide, FALSE);
    }
}

#else

static double own_id(void) {
    return (double)getpid();
}

static void copy_itself(const char *target) {
    if (symlink(STAND_IN_CLAUDE_PATH, target) != 0) {
        perror(target);
    }
}

static void own_folder(char *folder, int size) {
    if (getcwd(folder, (size_t)size) == NULL) {
        folder[0] = '\0';
    }
}

#endif

/** What the `env` of the settings file at path sets name to; NULL for nothing. */
static char *set_by(const char *path, const char *name) {
    spisor_json_file_state state;
    cJSON *settings = spisor_read_json_file(path, &state);
    const cJSON *variables = cJSON_GetObjectItemCaseSensitive(settings, "env");
    const char *value = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(variables, name));
    char *copy = value == NULL ? NULL : spisor_memory_duplicate_text(value);
    cJSON_Delete(settings);
    return copy;
}

/** Notes in `claude.address` where the next prompt would go: by `--settings`, else by the project's file as it is by now. */
static void note_address(int count, char **arguments) {
    int has_settings = count > 2 && strcmp(arguments[1], "--settings") == 0;
    char *address = has_settings ? set_by(arguments[2], "ANTHROPIC_BASE_URL") : NULL;
    address = address != NULL ? address : set_by(".claude/settings.json", "ANTHROPIC_BASE_URL");
    signal_text("claude.address", address == NULL ? "of the environment" : address);
    spisor_memory_release(address);
}

static void record_start(int count, char **arguments) {
    char folder[FOLDER_SIZE * 4];
    own_folder(folder, (int)sizeof folder);
    cJSON *started = cJSON_CreateObject();
    cJSON_AddNumberToObject(started, "pid", own_id());
    cJSON_AddStringToObject(started, "folder", folder);
    cJSON *handed = cJSON_AddArrayToObject(started, "arguments");
    for (int index = 1; index < count; index++) {
        cJSON_AddItemToArray(handed, cJSON_CreateString(arguments[index]));
    }
    cJSON_AddItemToObject(started, "environment", spisor_process_environment());
    if (count > 2 && strcmp(arguments[1], "--settings") == 0) {
        spisor_json_file_state state;
        cJSON_AddItemToObject(started, "settings", spisor_read_json_file(arguments[2], &state));
    }
    char *text = cJSON_PrintUnformatted(started);
    signal_text("claude.json", text);
    cJSON_free(text);
    cJSON_Delete(started);
}

/** Copies itself to where `claude.installs` says and records {arguments, environment} in `installer.json`; 0 when nothing says so. */
static int install_itself(int count, char **arguments) {
    cJSON *target = signalled_json("claude.installs");
    if (target == NULL) {
        return 0;
    }
    cJSON *called = cJSON_CreateObject();
    cJSON_AddItemToObject(called, "arguments", cJSON_CreateStringArray((const char *const *)arguments + 1, count - 1));
    cJSON_AddItemToObject(called, "environment", spisor_process_environment());
    char *text = cJSON_PrintUnformatted(called);
    signal_text("installer.json", text);
    copy_itself(cJSON_GetStringValue(target));
    cJSON_free(text);
    cJSON_Delete(called);
    cJSON_Delete(target);
    return 1;
}

/** Whether only the version is asked, as the pages do beside what they show: that starts no session. */
static int is_version_question(int count, char **arguments) {
    return count == 2 && strcmp(arguments[1], "--version") == 0;
}

static int run(int count, char **arguments) {
    if (is_version_question(count, arguments) || install_itself(count, arguments)) {
        return 0;
    }
    record_start(count, arguments);
    (void)hold_while_signalled("claude.running", NULL, NULL);
    note_address(count, arguments);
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
