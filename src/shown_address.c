#include "shown_address.h"

#include <ctype.h>
#include <string.h>

#include "spisor/allocation.h"
#include "text.h"

#define UNREADABLE_ADDRESS "an address that cannot be read"
#define SEPARATORS "/\\"
#define SCHEME_END "://"
#define PARAMETER_SIGNS ";&"
#define SIGNS_BEHIND "?#" PARAMETER_SIGNS
/** The user git is reached by over ssh everywhere, which is no key. */
#define USER_OF_ALL "git"

typedef struct text_part {
    const char *start;
    size_t length;
} text_part;

/** `<scheme><login>@<place><behind>`, each part empty where there is none. */
typedef struct address_parts {
    text_part scheme;
    text_part login;
    text_part place;
    text_part behind;
    int is_readable;
} address_parts;

static int is_separator(char character) {
    return character != '\0' && strchr(SEPARATORS, character) != NULL;
}

static int is_folder(const char *address) {
    int has_drive = isalpha((unsigned char)address[0]) && address[1] == ':' && is_separator(address[2]);
    int is_beside = address[0] == '.' && (address[1] == '\0' || address[1] == '.' || is_separator(address[1]));
    int is_below_user = address[0] == '~' && (address[1] == '\0' || is_separator(address[1]));
    return has_drive || is_beside || is_below_user || (is_separator(address[0]) && !is_separator(address[1]));
}

/** The length of a scheme and what ends it, 0 for an address without one. */
static size_t scheme_length(const char *address) {
    size_t length = 0;
    while (isalnum((unsigned char)address[length]) || (address[length] != '\0' && strchr("+-.", address[length]) != NULL)) {
        length++;
    }
    return length > 0 && strncmp(address + length, SCHEME_END, strlen(SCHEME_END)) == 0 ? length + strlen(SCHEME_END) : 0;
}

static const char *last_at(text_part part) {
    for (size_t index = part.length; index > 0; index--) {
        if (part.start[index - 1] == '@') {
            return part.start + index - 1;
        }
    }
    return NULL;
}

/** The length of place up to what follows a `;` or a `&` in its last part, behind which a server may be handed a key. */
static size_t length_before_parameters(text_part place) {
    size_t begin = place.length;
    while (begin > 0 && is_separator(place.start[begin - 1])) {
        begin--;
    }
    while (begin > 0 && !is_separator(place.start[begin - 1])) {
        begin--;
    }
    size_t length = begin + strcspn(place.start + begin, PARAMETER_SIGNS);
    return length < place.length ? length : place.length;
}

/** @implNote A key may hold any of the signs that end the part it is in, and then a later `@` is what ends it. */
static address_parts parts_of(const char *address) {
    address_parts parts = {{address, 0}, {address, 0}, {address, strlen(address)}, {address + strlen(address), 0}, 1};
    if (is_folder(address)) {
        return parts;
    }
    parts.scheme.length = scheme_length(address);
    const char *start = address + parts.scheme.length;
    text_part authority = {start, strcspn(start, "/\\?#")};
    const char *at = last_at(authority);
    parts.login = (text_part){start, at == NULL ? 0 : (size_t)(at - start)};
    parts.place.start = at == NULL ? start : at + 1;
    parts.place.length = strcspn(parts.place.start, "?#");
    parts.place.length = parts.scheme.length > 0 ? length_before_parameters(parts.place) : parts.place.length;
    parts.behind.start = parts.place.start + parts.place.length;
    parts.behind.length = strlen(parts.behind.start);
    int has_colon = memchr(start, ':', at == NULL ? authority.length : parts.login.length) != NULL;
    int may_go_on = parts.scheme.length > 0 || has_colon || is_separator(address[0]);
    int is_ended_later = strchr(start + authority.length, '@') != NULL;
    parts.is_readable = parts.place.length > 0 && !(may_go_on && is_ended_later);
    return parts;
}

static char *copy_of(text_part part) {
    char *copy = spisor_memory_allocate(part.length + 1);
    if (copy != NULL) {
        memcpy(copy, part.start, part.length);
        copy[part.length] = '\0';
    }
    return copy;
}

static char *shown_of(const address_parts *parts) {
    if (!parts->is_readable) {
        return spisor_memory_duplicate_text(UNREADABLE_ADDRESS);
    }
    char *scheme = copy_of(parts->scheme);
    char *place = copy_of(parts->place);
    const char *both[2] = {scheme, place};
    char *shown = scheme == NULL || place == NULL ? NULL : joined_text(both, 2);
    spisor_memory_release(scheme);
    spisor_memory_release(place);
    return shown;
}

static const char *trimmed(const char *address) {
    return address + strspn(address, " \t");
}

char *shown_address(const char *address) {
    address_parts parts = parts_of(trimmed(address));
    return shown_of(&parts);
}

/** text, freed, with by in each place of part; text itself for an empty part, NULL for NULL and when memory runs out. */
static char *with_replaced(char *text, text_part part, const char *by) {
    char *what = part.length == 0 || text == NULL ? NULL : copy_of(part);
    const char *found = what == NULL ? NULL : strstr(text, what);
    int is_out_of_memory = part.length > 0 && what == NULL;
    while (found != NULL) {
        char *before = copy_of((text_part){text, (size_t)(found - text)});
        const char *parts[3] = {before, by, found + part.length};
        char *replaced = before == NULL ? NULL : joined_text(parts, 3);
        size_t next = (size_t)(found - text) + strlen(by);
        spisor_memory_release(before);
        spisor_memory_release(text);
        text = replaced;
        found = text == NULL ? NULL : strstr(text + next, what);
    }
    spisor_memory_release(what);
    if (is_out_of_memory) {
        spisor_memory_release(text);
        return NULL;
    }
    return text;
}

static int digit_of(char character) {
    return isdigit((unsigned char)character) ? character - '0' : tolower((unsigned char)character) - 'a' + 10;
}

/** A copy of part with each `%41` as the byte it stands for. */
static char *decoded(text_part part) {
    char *copy = copy_of(part);
    char *end = copy;
    for (const char *at = copy; at != NULL && *at != '\0'; at++) {
        int is_encoded = at[0] == '%' && isxdigit((unsigned char)at[1]) && isxdigit((unsigned char)at[2]);
        int byte = is_encoded ? digit_of(at[1]) * 16 + digit_of(at[2]) : (unsigned char)*at;
        *end++ = (char)(byte == 0 ? '%' : byte);
        at += is_encoded ? 2 : 0;
    }
    if (end != NULL) {
        *end = '\0';
    }
    return copy;
}

/** Whether text repeats part, 1 too when memory runs out, which *is_whole then tells. */
static int repeats(const char *text, text_part part, int *is_whole) {
    if (part.length == 0) {
        return 0;
    }
    char *key = decoded(part);
    char *plain = decoded((text_part){text, strlen(text)});
    *is_whole = *is_whole && key != NULL && plain != NULL;
    int is_repeated = key == NULL || plain == NULL || strstr(plain, key) != NULL;
    spisor_memory_release(key);
    spisor_memory_release(plain);
    return is_repeated;
}

static int repeats_login(const char *text, text_part login, int *is_whole) {
    const char *colon = memchr(login.start, ':', login.length);
    text_part user = {login.start, colon == NULL ? login.length : (size_t)(colon - login.start)};
    text_part password = {user.start + user.length, 0};
    if (colon != NULL) {
        password = (text_part){colon + 1, login.length - user.length - 1};
    }
    int is_of_all = user.length == strlen(USER_OF_ALL) && strncmp(user.start, USER_OF_ALL, user.length) == 0;
    return (!is_of_all && repeats(text, user, is_whole)) || repeats(text, password, is_whole);
}

/** Whether text repeats a value of behind, `;name=value?name=value&other#fragment`. */
static int repeats_behind(const char *text, text_part behind, int *is_whole) {
    const char *at = behind.start;
    while (*at != '\0') {
        at += strspn(at, SIGNS_BEHIND);
        size_t length = strcspn(at, SIGNS_BEHIND);
        const char *equals = memchr(at, '=', length);
        const char *value = equals == NULL ? at : equals + 1;
        if (repeats(text, (text_part){value, length - (size_t)(value - at)}, is_whole)) {
            return 1;
        }
        at += length;
    }
    return 0;
}

int hide_in_text(const char *text, const char *address, char **shown) {
    const char *whole = trimmed(address);
    address_parts parts = parts_of(whole);
    char *place = shown_of(&parts);
    text_part login = {parts.login.start, parts.login.length == 0 ? 0 : parts.login.length + 1};
    *shown = place == NULL ? NULL : spisor_memory_duplicate_text(text);
    *shown = with_replaced(*shown, (text_part){whole, strlen(whole)}, place);
    *shown = with_replaced(*shown, login, "");
    *shown = with_replaced(*shown, parts.behind, "");
    int is_whole = *shown != NULL;
    int is_left_out = is_whole && (!parts.is_readable || repeats_login(*shown, parts.login, &is_whole) ||
                                   repeats_behind(*shown, parts.behind, &is_whole));
    spisor_memory_release(place);
    if (is_left_out || !is_whole) {
        spisor_memory_release(*shown);
        *shown = NULL;
    }
    return is_whole;
}
