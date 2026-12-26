#ifndef ENVIRONMENT_SETTINGS_ARGUMENTS_H
#define ENVIRONMENT_SETTINGS_ARGUMENTS_H

#include <stddef.h>

/** Settings files Claude Code can be told to read, one bit each. */
typedef enum settings_source {
    USERS_SETTINGS = 1,
    PROJECTS_SETTINGS = 2,
    LOCAL_SETTINGS = 4,
    EVERY_SETTINGS = USERS_SETTINGS | PROJECTS_SETTINGS | LOCAL_SETTINGS
} settings_source;

/** What the arguments of a launch say of its settings, borrowed from them. */
typedef struct settings_arguments {
    /** What the last `--settings` before `--` gives, NULL for none. */
    const char *settings;
    /** The same behind `--`, which is a word of the prompt, or an option after one whose value is `--`. */
    const char *settings_behind;
    /** The files `--setting-sources` leaves, as settings_source has them. */
    int sources;
    /** Whether `--bare` is among them. */
    int is_bare;
} settings_arguments;

/**
 * Reads the count arguments that follow `cc`.
 *
 * @implNote Measured with Claude Code 2.1.358: the last of either option counts alone, its value may stand in the same word
 * behind a `=` and is the next word whatever that is, and a name `--setting-sources` does not know ends Claude Code. What
 * options besides these two take a value is not known here, so one of theirs that reads as an option is taken for it.
 */
settings_arguments read_settings_arguments(const char *const *arguments, size_t count);

#endif
