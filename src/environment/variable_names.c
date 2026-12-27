#include "environment/variable_names.h"

#include <string.h>

#include "system.h"

static char folded(char letter) {
    return IS_WINDOWS && letter >= 'a' && letter <= 'z' ? (char)(letter - 'a' + 'A') : letter;
}

int is_variable_with(const char *name, const char *prefix) {
    while (*prefix != '\0' && folded(*name) == folded(*prefix)) {
        name++;
        prefix++;
    }
    return *prefix == '\0';
}

int is_variable(const char *name, const char *expected) {
    return strlen(name) == strlen(expected) && is_variable_with(name, expected);
}
