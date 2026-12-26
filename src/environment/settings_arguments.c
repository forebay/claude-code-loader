#include "environment/settings_arguments.h"

#include <string.h>

#include "claude.h"

/** What the argument at *at gives to option, *at moved to where it ends; NULL when it is another or gives nothing. */
static const char *value_of(const char *const *arguments, size_t count, const char *option, size_t *at) {
    const char *argument = arguments[*at];
    size_t length = strlen(option);
    if (strncmp(argument, option, length) != 0) {
        return NULL;
    }
    if (argument[length] == '=') {
        return argument + length + 1;
    }
    return argument[length] == '\0' && *at + 1 < count ? arguments[++*at] : NULL;
}

/** The source the length characters at name are, trimmed; 0 for none. */
static int source_named(const char *name, size_t length) {
    static const struct {
        const char *name;
        settings_source source;
    } SOURCES[] = {{"user", USERS_SETTINGS}, {"project", PROJECTS_SETTINGS}, {"local", LOCAL_SETTINGS}};
    size_t blank = strspn(name, " \t");
    blank = blank < length ? blank : length;
    name += blank;
    length -= blank;
    while (length > 0 && strchr(" \t", name[length - 1]) != NULL) {
        length--;
    }
    for (size_t index = 0; index < sizeof SOURCES / sizeof *SOURCES; index++) {
        if (strlen(SOURCES[index].name) == length && strncmp(SOURCES[index].name, name, length) == 0) {
            return SOURCES[index].source;
        }
    }
    return 0;
}

static int sources_in(const char *list) {
    int sources = 0;
    while (*list != '\0') {
        size_t length = strcspn(list, ",");
        sources |= source_named(list, length);
        list += length;
        list += *list == ',';
    }
    return sources;
}

/** Reads the argument at *at, *at moved to where it ends. */
static void read_argument(const char *const *arguments, size_t count, int is_behind, size_t *at, settings_arguments *read) {
    const char *settings = value_of(arguments, count, CLAUDE_SETTINGS_ARGUMENT, at);
    const char *sources = settings != NULL || is_behind ? NULL : value_of(arguments, count, CLAUDE_SOURCES_ARGUMENT, at);
    if (settings != NULL) {
        *(is_behind ? &read->settings_behind : &read->settings) = settings;
    } else if (sources != NULL) {
        read->sources = sources_in(sources);
    } else if (!is_behind && strcmp(arguments[*at], CLAUDE_BARE_ARGUMENT) == 0) {
        read->is_bare = 1;
    }
}

settings_arguments read_settings_arguments(const char *const *arguments, size_t count) {
    settings_arguments read = {NULL, NULL, EVERY_SETTINGS, 0};
    int is_behind = 0;
    for (size_t at = 0; at < count; at++) {
        if (!is_behind && strcmp(arguments[at], "--") == 0) {
            is_behind = 1;
        } else {
            read_argument(arguments, count, is_behind, &at, &read);
        }
    }
    return read;
}
