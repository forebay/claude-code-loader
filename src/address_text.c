#include "address_text.h"

#include <ctype.h>
#include <string.h>

#include "spisor/allocation.h"
#include "text.h"

#define AFTER_THE_PATH "?#"

/** The path of address, a url the library takes, borrowed, and its length without a `/` at its end. */
static const char *path_of(const char *address, size_t *length) {
    const char *host = strstr(address, "://") + 3;
    const char *path = host + strcspn(host, "/" AFTER_THE_PATH);
    *length = strcspn(path, AFTER_THE_PATH);
    while (*length > 0 && path[*length - 1] == '/') {
        (*length)--;
    }
    return path;
}

static int begins_with_scheme(const char *text, const char *scheme) {
    while (*scheme != '\0' && tolower((unsigned char)*text) == *scheme) {
        text++;
        scheme++;
    }
    return *scheme == '\0';
}

/** What follows the user part of text, borrowed, with *scheme the one it names; NULL when it has no user part. */
static const char *behind_user_part(const char *text, const char **scheme) {
    static const char *const SCHEMES[2] = {"http://", "https://"};
    for (size_t index = 0; index < 2; index++) {
        if (begins_with_scheme(text, SCHEMES[index])) {
            const char *authority = text + strlen(SCHEMES[index]);
            const char *at = authority + strcspn(authority, "/\\" AFTER_THE_PATH);
            while (at > authority && at[-1] != '@') {
                at--;
            }
            *scheme = SCHEMES[index];
            return at == authority ? NULL : at;
        }
    }
    return NULL;
}

static int is_origin_read(const char *url, read_address *address) {
    size_t length = 0;
    if (!download_origin_text(url, address->origin, sizeof address->origin)) {
        return 0;
    }
    (void)path_of(url, &length);
    address->has_path = length > 0;
    return 1;
}

int address_read(const char *text, read_address *address) {
    const char *parts[2] = {NULL, NULL};
    *address = (read_address){ADDRESS_UNREADABLE, "", 0};
    if (is_origin_read(text, address)) {
        address->kind = ADDRESS_WHOLE;
        return 1;
    }
    parts[1] = behind_user_part(text, &parts[0]);
    if (parts[1] == NULL) {
        return 1;
    }
    char *without_login = joined_text(parts, 2);
    if (without_login != NULL && is_origin_read(without_login, address)) {
        address->kind = ADDRESS_WITH_LOGIN;
    }
    int is_read = without_login != NULL;
    spisor_memory_release(without_login);
    return is_read;
}

int is_same_address(const char *first, const char *other) {
    size_t first_length;
    size_t other_length;
    if (!download_same_origin(first, other)) {
        return 0;
    }
    const char *first_path = path_of(first, &first_length);
    const char *other_path = path_of(other, &other_length);
    return first_length == other_length && memcmp(first_path, other_path, first_length) == 0;
}

int is_same_port_here(const char *first, const char *other) {
    char first_origin[DOWNLOAD_ORIGIN_TEXT_SIZE];
    char other_origin[DOWNLOAD_ORIGIN_TEXT_SIZE];
    return download_is_loopback_url(first) && download_is_loopback_url(other) &&
           download_origin_text(first, first_origin, sizeof first_origin) &&
           download_origin_text(other, other_origin, sizeof other_origin) &&
           strcmp(strrchr(first_origin, ':'), strrchr(other_origin, ':')) == 0;
}
