#include "nothing_started.h"

#include <string.h>

#include "spisor/allocation.h"

char *unstarted_text(const char *message) {
    char *text = spisor_memory_duplicate_text(message);
    size_t length = text == NULL ? 0 : strlen(text);
    size_t end = strlen(NOTHING_STARTED);
    if (length >= end && strcmp(text + length - end, NOTHING_STARTED) == 0) {
        text[length - end] = '\0';
    }
    return text;
}
