#include "address_text.h"

#include <string.h>

#include "download/origin.h"
#include "spisor/allocation.h"
#include "text.h"

#define AFTER_THE_PATH "?#"
#define UNSHOWN "..."

/** Where what stands behind the scheme of address begins; address itself when it names none. */
static const char *behind_scheme(const char *address) {
    const char *end = strstr(address, "://");
    return end == NULL || end > address + strcspn(address, "/?#@") + 1 ? address : end + 3;
}

/** The path of address, borrowed, and its length without a `/` at its end. */
static const char *path_of(const char *address, size_t *length) {
    const char *behind = behind_scheme(address);
    const char *path = behind + strcspn(behind, "/" AFTER_THE_PATH);
    *length = strcspn(path, AFTER_THE_PATH);
    while (*length > 0 && path[*length - 1] == '/') {
        (*length)--;
    }
    return path;
}

int is_same_address(const char *first, const char *other) {
    size_t first_length;
    size_t other_length;
    const char *first_path = path_of(first, &first_length);
    const char *other_path = path_of(other, &other_length);
    return download_same_origin(first, other) && first_length == other_length &&
           memcmp(first_path, other_path, first_length) == 0;
}

/** What of address follows its scheme and may be told, borrowed. */
static const char *behind_user_part(const char *address) {
    char origin[DOWNLOAD_ORIGIN_TEXT_SIZE];
    const char *user_end = strrchr(address, '@');
    if (user_end == NULL || download_origin_text(address, origin, sizeof origin)) {
        return behind_scheme(address);
    }
    return address + strcspn(address, AFTER_THE_PATH) < user_end ? UNSHOWN : user_end + 1;
}

char *shown_address(const char *address) {
    const char *behind = behind_user_part(address);
    size_t scheme = (size_t)(behind_scheme(address) - address);
    size_t length = strcspn(behind, AFTER_THE_PATH);
    char *shown = spisor_memory_allocate(scheme + length + sizeof UNSHOWN);
    if (shown == NULL) {
        return NULL;
    }
    memcpy(shown, address, scheme);
    memcpy(shown + scheme, behind, length);
    shown[scheme + length] = '\0';
    if (!is_sendable_text(shown)) {
        memcpy(shown, UNSHOWN, sizeof UNSHOWN);
    }
    return shown;
}
