#include "environment/settings_arguments.h"

#include <string.h>

#include "claude.h"
#include "text.h"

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

static const char *background_option(const char *argument) {
    static const char *const BACKGROUND[] = CLAUDE_BACKGROUND_ARGUMENTS;
    for (size_t index = 0; index < sizeof BACKGROUND / sizeof *BACKGROUND; index++) {
        if (strcmp(BACKGROUND[index], argument) == 0) {
            return argument;
        }
    }
    return NULL;
}

static const claude_elsewhere *elsewhere_option(const char *argument) {
    size_t length = strcspn(argument, "=");
    const claude_elsewhere *option = CLAUDE_ELSEWHERE;
    while (option->name != NULL && (option->name[0] != '-' || strlen(option->name) != length || strncmp(option->name, argument, length) != 0)) {
        option++;
    }
    return option->name == NULL ? NULL : option;
}

/** Reads the option at `at`. */
static void read_option(const char *const *arguments, size_t count, size_t at, settings_arguments *read) {
    const char *settings = value_of(arguments, count, CLAUDE_SETTINGS_ARGUMENT, at);
    const char *sources = value_of(arguments, count, CLAUDE_SOURCES_ARGUMENT, at);
    const char *root = value_of(arguments, count, CLAUDE_PROJECT_ROOT_ARGUMENT, at);
    read->is_settings_unsure = read->is_settings_unsure || (read->is_unsure && settings != NULL);
    read->project_root = root != NULL ? root : read->project_root;
    read->background = read->background != NULL ? read->background : background_option(arguments[at]);
    read->elsewhere = read->elsewhere != NULL || read->is_unsure ? read->elsewhere : elsewhere_option(arguments[at]);
    read->settings = settings != NULL ? settings : read->settings;
    read->sources = sources != NULL ? sources_in(sources) : read->sources;
}

settings_arguments read_settings_arguments(const char *const *arguments, size_t count) {
    settings_arguments read = {.sources = EVERY_SETTINGS};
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
    read.sources = read.is_unsure ? EVERY_SETTINGS : is_restricted ? 0 : read.sources;
    return read;
}

const char *settings_given_at(const char *const *arguments, size_t count, size_t at) {
    return value_of(arguments, count, CLAUDE_SETTINGS_ARGUMENT, at);
}

/** How many words the option at `at` is made of when it is `--settings`, 0 for another. */
static size_t settings_words(const char *const *arguments, size_t count, size_t at) {
    return settings_given_at(arguments, count, at) == NULL ? 0 : arguments[at][strlen(CLAUDE_SETTINGS_ARGUMENT)] == '=' ? 1 : 2;
}

static int keep_arguments(cJSON *kept, const char *const *arguments, size_t count) {
    size_t end = read_settings_arguments(arguments, count).end;
    int are_kept = 1;
    for (size_t at = 0; are_kept && at < count;) {
        size_t dropped = at < end ? settings_words(arguments, count, at) : 0;
        size_t words = at + 1 < end && is_one_of(CLAUDE_VALUED_OPTIONS, arguments[at]) ? 2 : 1;
        for (size_t word = 0; are_kept && dropped == 0 && word < words; word++) {
            are_kept = add_text_to(kept, arguments[at + word]);
        }
        at += dropped == 0 ? words : dropped;
    }
    return are_kept;
}

claude_word_kind settings_place(const char *const *arguments, size_t count) {
    const claude_word *word = CLAUDE_WORDS;
    while (count > 0 && word->name != NULL && strcmp(word->name, arguments[0]) != 0) {
        word++;
    }
    int is_promptless = count > 1 && word->promptless != NULL && is_one_of(word->promptless, arguments[1]);
    return count == 0      ? CLAUDE_WORD_BEHIND_SETTINGS
           : is_promptless ? CLAUDE_WORD_WITHOUT_SETTINGS
                           : word->kind;
}

cJSON *arguments_with_settings(const char *const *arguments, size_t count, const char *path) {
    size_t in_front = settings_place(arguments, count) == CLAUDE_WORD_BEFORE_SETTINGS;
    const char *const *behind = in_front == 0 ? arguments : arguments + in_front;
    cJSON *kept = cJSON_CreateArray();
    if (kept != NULL && (in_front == 0 || add_text_to(kept, arguments[0])) && add_text_to(kept, CLAUDE_SETTINGS_ARGUMENT) &&
        add_text_to(kept, path) && keep_arguments(kept, behind, count - in_front)) {
        return kept;
    }
    cJSON_Delete(kept);
    return NULL;
}
