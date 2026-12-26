#include "environment/settings_arguments.h"

#include <string.h>

#include "claude.h"

#define SOURCES_NOT_GIVEN (-1)

/** What the argument at `at` gives to option, in its own word or in the next; NULL when it is another or gives nothing. */
static const char *value_of(const char *const *arguments, size_t count, const char *option, size_t at) {
    const char *argument = arguments[at];
    size_t length = strlen(option);
    if (strncmp(argument, option, length) != 0) {
        return NULL;
    }
    if (argument[length] == '=') {
        return argument + length + 1;
    }
    return argument[length] == '\0' && at + 1 < count ? arguments[at + 1] : NULL;
}

static int is_one_of(const char *const *options, const char *argument) {
    while (*options != NULL && strcmp(*options, argument) != 0) {
        options++;
    }
    return *options != NULL;
}

static int looks_like_option(const char *argument) {
    return argument[0] == '-' && argument[1] != '\0';
}

/** Whether argument says by its form that the next is not its value, or is an option known to take none that is one. */
static int leaves_next(const char *argument) {
    int is_long = strncmp(argument, "--", 2) == 0;
    int has_value_in_it = is_long ? strchr(argument, '=') != NULL : strlen(argument) > 2;
    return !looks_like_option(argument) || has_value_in_it || is_one_of(CLAUDE_OTHER_OPTIONS, argument);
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

/** Reads the option at `at`. */
static void read_option(const char *const *arguments, size_t count, size_t at, settings_arguments *read) {
    const char *settings = value_of(arguments, count, CLAUDE_SETTINGS_ARGUMENT, at);
    const char *sources = value_of(arguments, count, CLAUDE_SOURCES_ARGUMENT, at);
    read->settings = settings != NULL ? settings : read->settings;
    read->sources = sources != NULL ? sources_in(sources) : read->sources;
}

static int sources_left(int given, int is_restricted) {
    int unasked = is_restricted ? 0 : EVERY_SETTINGS;
    return given == SOURCES_NOT_GIVEN ? unasked : given;
}

settings_arguments read_settings_arguments(const char *const *arguments, size_t count) {
    settings_arguments read = {NULL, SOURCES_NOT_GIVEN, 0, 0, 0};
    int is_restricted = 0;
    int is_value = 0;
    for (; read.end < count && (is_value || strcmp(arguments[read.end], "--") != 0); read.end++) {
        const char *argument = arguments[read.end];
        int takes_next = !is_value && is_one_of(CLAUDE_VALUED_OPTIONS, argument);
        read.is_bare = read.is_bare || strcmp(argument, CLAUDE_BARE_ARGUMENT) == 0;
        if (!is_value) {
            read_option(arguments, count, read.end, &read);
            is_restricted = is_restricted || strcmp(argument, CLAUDE_RESTRICTED_ARGUMENT) == 0;
            read.is_unsure = read.is_unsure || (!takes_next && !leaves_next(argument) && read.end + 1 < count &&
                                                looks_like_option(arguments[read.end + 1]));
        }
        is_value = takes_next;
    }
    read.sources = read.is_unsure ? EVERY_SETTINGS : sources_left(read.sources, is_restricted);
    return read;
}

const char *settings_given_at(const char *const *arguments, size_t count, size_t at) {
    return value_of(arguments, count, CLAUDE_SETTINGS_ARGUMENT, at);
}
