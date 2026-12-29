#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "download/fetch.h"
#include "process_environment.h"
#include "spisor/allocation.h"
#include "stand_in_signals.h"

#include <stdio.h>
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "cli/arguments.h"
#else
#include <unistd.h>
#endif

/**
 * @file
 * Stands in for Claude Code: writes {pid, folder, arguments, environment, settings}, the last what `--settings` names, to `claude.json`, stays while `claude.running` is there,
 * tells in `claude.address` whom it would ask then, notes a Ctrl+C in `claude.interrupted` and goes on, as Claude Code does, and exits with the code in `claude.exit`.
 * Where `claude.asks` holds {path, body}, it posts body to path at the address it goes by and adds {status, reply} to what it writes.
 * Started as a session that only asks for `--version`, it prints STAND_IN_VERSION and records nothing.
 * Where `claude.installs` names a path it stands in for the vendor's installer, and puts itself there as Claude Code instead.
 */

#define FOLDER_SIZE 1024
#define STAND_IN_VERSION "stand-in (Claude Code)"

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

typedef struct heard_reply {
    char *text;
    size_t length;
} heard_reply;

static download_verdict hear_reply(void *context, const uint8_t *bytes, size_t length) {
    heard_reply *heard = context;
    char *longer = spisor_memory_reallocate(heard->text, heard->length + length + 1);
    if (longer == NULL) {
        return DOWNLOAD_STOP;
    }
    memcpy(longer + heard->length, bytes, length);
    heard->text = longer;
    heard->length += length;
    longer[heard->length] = '\0';
    return DOWNLOAD_CONTINUE;
}

/** What name is for Claude Code: by its settings, else by the environment; "" for unset. */
static const char *known_as(const cJSON *started, const char *name) {
    const cJSON *settings = cJSON_GetObjectItemCaseSensitive(started, "settings");
    const char *set = cJSON_GetStringValue(
        cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(settings, "env"), name));
    const char *found = cJSON_GetStringValue(
        cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(started, "environment"), name));
    return set != NULL ? set : found != NULL ? found : "";
}

static void post(const char *url, const char *authorization, const char *body, cJSON *started) {
    static const char *const LINES[] = {"anthropic-version: 2023-06-01", NULL};
    heard_reply heard = {NULL, 0};
    download_request request;
    download_answer answer;
    download_stream stream;
    memset(&request, 0, sizeof request);
    memset(&answer, 0, sizeof answer);
    memset(&stream, 0, sizeof stream);
    request.size = sizeof request;
    answer.size = sizeof answer;
    stream.size = sizeof stream;
    request.url = url;
    request.method = "POST";
    request.body = (const uint8_t *)body;
    request.body_length = strlen(body);
    request.content_type = "application/json";
    request.header_lines = LINES;
    request.authorization = authorization;
    request.deadline_milliseconds = LONGEST_HOLD_MILLISECONDS;
    stream.context = &heard;
    stream.bytes = hear_reply;
    download_fetch_streamed(&request, &stream, &answer);
    cJSON_AddNumberToObject(started, "status", (double)answer.status);
    cJSON_AddStringToObject(started, "reply", heard.text != NULL ? heard.text : answer.detail);
    download_answer_release(&answer);
    spisor_memory_release(heard.text);
}

static void ask_front_door(cJSON *started) {
    cJSON *question = signalled_json("claude.asks");
    if (question == NULL) {
        return;
    }
    const char *parts[2] = {known_as(started, "ANTHROPIC_BASE_URL"),
                            cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(question, "path"))};
    const char *words[2] = {"Bearer ", known_as(started, "ANTHROPIC_AUTH_TOKEN")};
    char *url = spisor_joined_text(parts, 2);
    char *authorization = spisor_joined_text(words, 2);
    char *body = cJSON_PrintUnformatted(cJSON_GetObjectItemCaseSensitive(question, "body"));
    post(url, authorization, body, started);
    cJSON_free(body);
    spisor_memory_release(authorization);
    spisor_memory_release(url);
    cJSON_Delete(question);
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
    ask_front_door(started);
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

/** Whether a loader hands on the version question of its user, behind what it adds itself. */
static int is_handed_version_question(int count, char **arguments) {
    return count > 2 && strcmp(arguments[count - 1], "--version") == 0;
}

static int run(int count, char **arguments) {
    if (is_handed_version_question(count, arguments)) {
        puts(STAND_IN_VERSION);
        return 0;
    }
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
