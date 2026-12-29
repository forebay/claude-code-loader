#include "environment/full_id.h"

#include <ctype.h>
#include <string.h>

#include "spisor/allocation.h"

char *mapped_full_id(const char *provider, const char *model) {
    const char *parts[3] = {provider, ":", model};
    return spisor_joined_text(parts, 3);
}

char *listed_full_id(const char *provider, const char *id) {
    return is_of_provider(id, provider) ? spisor_joined_text(&id, 1) : mapped_full_id(provider, id);
}

const char *shown_id(const char *full) {
    const char *end = strchr(full, ':');
    return end == NULL ? full : end + 1;
}

int is_of_provider(const char *full, const char *provider) {
    size_t length = strlen(provider);
    return strncmp(full, provider, length) == 0 && full[length] == ':';
}

int is_of_provider_in_another_case(const char *full, const char *provider) {
    const char *rest = full;
    for (const char *letter = provider; *letter != '\0'; letter++, rest++) {
        if (tolower((unsigned char)*rest) != tolower((unsigned char)*letter)) {
            return 0;
        }
    }
    return *rest == ':' && !is_of_provider(full, provider);
}
