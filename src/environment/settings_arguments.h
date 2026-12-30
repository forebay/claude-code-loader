#ifndef ENVIRONMENT_SETTINGS_ARGUMENTS_H
#define ENVIRONMENT_SETTINGS_ARGUMENTS_H

#include <stddef.h>

#include "cJSON.h"
#include "claude.h"

/** Settings files Claude Code can be told to read, one bit each. */
typedef enum settings_source {
    USERS_SETTINGS = 1,
    PROJECTS_SETTINGS = 2,
    LOCAL_SETTINGS = 4,
    EVERY_SETTINGS = USERS_SETTINGS | PROJECTS_SETTINGS | LOCAL_SETTINGS
} settings_source;

/** What the arguments of a launch say of its settings, borrowed from them. */
typedef struct settings_arguments {
    /** What the last `--settings` gives, NULL for none. */
    const char *settings;
    /** The files `--setting-sources` and `--restricted` leave, as settings_source has them. */
    int sources;
    int is_bare;
    /** The folder the last `--project-config-root` names, NULL for none. */
    const char *project_root;
    /** Where the options end, at a `--` or behind the last argument. */
    size_t end;
    /** Whether an option this program does not know stands before another, which may be its value. */
    int is_unsure;
    /** Whether a `--settings` stands behind such an option, so that whether it is one cannot be told. */
    int is_settings_unsure;
    /** The option that has the session go on in the background, borrowed; NULL for none. */
    const char *background;
    /** The option that has the work done elsewhere, NULL for none and where it may be the value of one this program does not know. */
    const claude_elsewhere *elsewhere;
} settings_arguments;

/**
 * Reads the count arguments that follow `cc`.
 *
 * @implNote Measured with Claude Code 2.1.358: the last of either option counts alone, the value of one stands in the same
 * word behind a `=` or is the next word whatever that is, `--` included, and a name `--setting-sources` does not know ends
 * Claude Code. `--bare` alone counts wherever it stands before the end, also as the value of another option. `--restricted`
 * leaves none of the files, whatever `--setting-sources` names. When it is unsure what is an option, every source is left,
 * so that no address goes unseen.
 */
settings_arguments read_settings_arguments(const char *const *arguments, size_t count);

/** How the count arguments that follow `cc` are handed settings of this program's own, by the first two of them. */
claude_word_kind settings_place(const char *const *arguments, size_t count);

/**
 * The arguments with `--settings path` in front of them, where it is an option whatever follows, or behind the first where
 * settings_place says CLAUDE_WORD_BEFORE_SETTINGS, and without each `--settings` read_settings_arguments goes by, which would
 * win over it; a list freed by the caller, NULL when memory runs out.
 */
cJSON *arguments_with_settings(const char *const *arguments, size_t count, const char *path);

/** What the argument at `at` gives to `--settings` if it is an option, NULL for another. */
const char *settings_given_at(const char *const *arguments, size_t count, size_t at);

#endif
