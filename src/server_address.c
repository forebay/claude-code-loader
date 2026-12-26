#include "server_address.h"

#include <string.h>

#include "spisor/allocation.h"
#include "text.h"

static char *copy_of(const char *text, size_t length) {
    char *copy = spisor_memory_allocate(length + 1);
    if (copy != NULL) {
        memcpy(copy, text, length);
        copy[length] = '\0';
    }
    return copy;
}

/** The host and port of url; a user and password before them, and all behind them, may be keys. */
static char *host_of(const char *url) {
    const char *scheme = strstr(url, "://");
    const char *host = scheme == NULL ? url : scheme + 3;
    size_t length = strcspn(host, "/\\?#");
    for (size_t index = length; index > 0; index--) {
        if (host[index - 1] == '@') {
            return copy_of(host + index, length - index);
        }
    }
    return copy_of(host, length);
}

/** @implNote A command may hold its arguments in the same text, so it ends at the first space after its folders. */
static char *name_of_command(const char *command) {
    const char *name = command;
    for (const char *at = command; *at != '\0'; at++) {
        if ((*at == '/' || *at == '\\') && at[1] != '\0') {
            name = at + 1;
        }
    }
    return copy_of(name, strcspn(name, " \t="));
}

static int is_one_of(const char *text, const char *const *words) {
    for (; *words != NULL; words++) {
        if (strcmp(text, *words) == 0) {
            return 1;
        }
    }
    return 0;
}

static int is_runner(const char *name) {
    static const char *const RUNNERS[] = {"npx", "npx.cmd", "bunx", "bunx.exe", "pnpx", "pnpx.cmd", "uvx", "uvx.exe", NULL};
    return is_one_of(name, RUNNERS);
}

/** Whether an argument is behind words that let another program run, so that it names that one: `cmd /c`. */
static int is_shell(const char *name) {
    static const char *const SHELLS[] = {"cmd", "cmd.exe", NULL};
    return is_one_of(name, SHELLS);
}

/**
 * The package a runner's arguments from first on name, NULL when that is not sure.
 *
 * @implNote Behind an option this does not know may stand its value, which may be a key.
 */
static const char *package_among(const cJSON *first) {
    static const char *const ALONE[] = {"-y", "--yes", "-q", "--quiet", NULL};
    const cJSON *argument = first;
    while (cJSON_IsString(argument) && is_one_of(argument->valuestring, ALONE)) {
        argument = argument->next;
    }
    const char *package = cJSON_GetStringValue(argument);
    return package == NULL || package[0] == '-' || strstr(package, "://") != NULL || strpbrk(package, "= \t") != NULL
               ? NULL
               : package;
}

static char *command_of(const char *command, const cJSON *arguments) {
    const cJSON *next = cJSON_IsArray(arguments) ? arguments->child : NULL;
    char *name = name_of_command(command);
    if (name != NULL && is_shell(name) && cJSON_IsString(next) && cJSON_IsString(next->next)) {
        spisor_memory_release(name);
        name = name_of_command(next->next->valuestring);
        next = next->next->next;
    }
    const char *package = name != NULL && is_runner(name) ? package_among(next) : NULL;
    if (package == NULL) {
        return name;
    }
    const char *parts[3] = {name, " ", package};
    char *whole = joined_text(parts, 3);
    spisor_memory_release(name);
    return whole;
}

char *server_address(const cJSON *server) {
    const char *url = json_text(server, "url");
    const char *command = json_text(server, "command");
    return url != NULL ? host_of(url) : command_of(command == NULL ? "" : command, member(server, "args"));
}
