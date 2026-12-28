#include "server_address.h"

#include <string.h>

#include "address_text.h"
#include "download/origin.h"
#include "spisor/allocation.h"
#include "text.h"

#define UNREADABLE_ADDRESS "an address that cannot be read"
#define VARIABLE_ADDRESS "an address with a variable in it"
#define SPACE " \t\r\n"
#define SEPARATORS "/\\"

static char *copy_of(const char *text, size_t length) {
    char *copy = spisor_memory_allocate(length + 1);
    if (copy != NULL) {
        memcpy(copy, text, length);
        copy[length] = '\0';
    }
    return copy;
}

static int ends_with(const char *text, size_t length, const char *end) {
    size_t count = strlen(end);
    return length >= count && memcmp(text + length - count, end, count) == 0;
}

/** Whether url has a `${...}` in it, which Claude Code puts a variable in the place of. */
static int has_variable(const char *url) {
    const char *begin = strstr(url, "${");
    return begin != NULL && strchr(begin, '}') != NULL;
}

/** url, freed, with the scheme of http in the place of the one of a web socket, which is reached at the same port. */
static char *as_http(const char *url) {
    static const char *const SOCKETS[2][2] = {{"ws://", "http://"}, {"wss://", "https://"}};
    for (size_t index = 0; index < 2; index++) {
        if (begins_with_scheme(url, SOCKETS[index][0])) {
            const char *parts[2] = {SOCKETS[index][1], url + strlen(SOCKETS[index][0])};
            return spisor_joined_text(parts, 2);
        }
    }
    return spisor_memory_duplicate_text(url);
}

/** The host of url, http or https, and its port where that is not the usual one; a key may stand in all the rest. */
static char *host_of_http(const char *url) {
    char origin[DOWNLOAD_ORIGIN_TEXT_SIZE];
    if (!download_origin_text(url, origin, sizeof origin)) {
        return spisor_memory_duplicate_text(has_variable(url) ? VARIABLE_ADDRESS : UNREADABLE_ADDRESS);
    }
    const char *host = strstr(origin, "://") + 3;
    const char *usual_port = strncmp(origin, "https", 5) == 0 ? ":443" : ":80";
    size_t length = strlen(host);
    return copy_of(host, ends_with(host, length, usual_port) ? length - strlen(usual_port) : length);
}

static char *host_of(const char *url) {
    char *http = as_http(url);
    char *host = http == NULL ? NULL : host_of_http(http);
    spisor_memory_release(http);
    return host;
}

/** command behind the folder of Windows that has a space in its name and holds most programs. */
static const char *behind_program_files(const char *command) {
    static const char *const FOLDERS[] = {":\\Program Files\\", ":\\Program Files (x86)\\"};
    for (size_t index = 0; index < 2; index++) {
        if (command[0] != '\0' && strncmp(command + 1, FOLDERS[index], strlen(FOLDERS[index])) == 0) {
            return command + 1 + strlen(FOLDERS[index]);
        }
    }
    return command;
}

/** Whether rest, what follows the first space of a command, may be the rest of a folder's name and not an argument. */
static int may_go_on_with_path(const char *rest) {
    const char *word = rest + strspn(rest, SPACE);
    return word[0] != '-' && word[0] != '"' && strchr(SEPARATORS, word[0]) == NULL && strpbrk(word, SEPARATORS) != NULL;
}

/** The length of the path at the start of command, which quotes may hold together; 0 when it is not sure where it ends. */
static size_t path_length(const char **command) {
    if (**command == '"') {
        const char *end = strchr(++*command, '"');
        return end == NULL ? 0 : (size_t)(end - *command);
    }
    *command = behind_program_files(*command);
    size_t length = strcspn(*command, SPACE);
    int is_folder_cut = memchr(*command, '/', length) != NULL || memchr(*command, '\\', length) != NULL;
    return is_folder_cut && may_go_on_with_path(*command + length) ? 0 : length;
}

/**
 * The name of the program command starts, empty when that is not sure.
 *
 * @implNote Some write the arguments into the same text, and a key among them may hold a slash.
 */
static char *name_of_command(const char *command) {
    size_t length = path_length(&command);
    size_t start = length;
    while (start > 0 && strchr(SEPARATORS, command[start - 1]) == NULL) {
        start--;
    }
    int is_program = memchr(command, '=', length) == NULL && memchr(command, '@', length) == NULL;
    return copy_of(command + start, is_program ? length - start : 0);
}

char *server_address(const cJSON *server) {
    const char *url = json_text(server, "url");
    const char *command = json_text(server, "command");
    return url != NULL ? host_of(url) : name_of_command(command == NULL ? "" : command);
}
