#include "temporary_folder.h"

#include <stdio.h>

#include "claude.h"
#include "program/environment.h"
#include "spisor/path.h"
#include "system.h"
#include "text.h"

#if !defined(_WIN32)
#include <unistd.h>
#endif

#define NAME_SIZE 48

static void write_own_name(char name[NAME_SIZE]) {
#if defined(_WIN32)
    snprintf(name, NAME_SIZE, CLAUDE_TEMPORARY_FOLDER);
#else
    snprintf(name, NAME_SIZE, CLAUDE_TEMPORARY_FOLDER "-%lu", (unsigned long)getuid());
#endif
}

/** The system's folder for passing files as the language Claude Code is written in finds it. */
static const char *systems_folder(const cJSON *environment) {
    static const char *const NAMED[] = {IS_WINDOWS ? "TEMP" : "TMPDIR", "TMP", "TEMP"};
    for (size_t index = 0; !IS_MAC && index < sizeof NAMED / sizeof *NAMED; index++) {
        const char *named = filled_text(spisor_program_variable(environment, NAMED[index]));
        if (named != NULL) {
            return named;
        }
    }
    return IS_WINDOWS ? "C:/Windows/temp" : "/tmp";
}

char *claude_temporary_folder(const cJSON *environment) {
    const char *chosen = filled_text(spisor_program_variable(environment, CLAUDE_TEMPORARY_VARIABLE));
    char name[NAME_SIZE];
    write_own_name(name);
    const char *segments[2] = {chosen != NULL ? chosen : systems_folder(environment), name};
    return spisor_path_join(IS_WINDOWS, segments, 2);
}
