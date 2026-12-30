#include "version.h"

#include <stdlib.h>
#include <string.h>

#include "claude.h"
#include "cli/refusal.h"
#include "program/command_answer.h"
#include "said.h"
#include "spisor/allocation.h"

#define VERSION_MILLISECONDS 15000
#define VERSION_NUMBERS 3
#define DIGITS "0123456789"

/** Fills numbers from the start of text, a version; the length it has there, 0 for none. */
static size_t read_version(const char *text, unsigned long *numbers) {
    const char *at = text;
    for (int index = 0; index < VERSION_NUMBERS; index++) {
        size_t digits = strspn(at, DIGITS);
        if (digits == 0 || digits > 9) {
            return 0;
        }
        numbers[index] = strtoul(at, NULL, 10);
        at += digits;
        if (index + 1 < VERSION_NUMBERS && *at++ != '.') {
            return 0;
        }
    }
    return (size_t)(at - text);
}

int claude_is_supported(const char *version) {
    unsigned long found[VERSION_NUMBERS];
    unsigned long lowest[VERSION_NUMBERS];
    if (read_version(version, found) == 0 || read_version(CLAUDE_LOWEST_VERSION, lowest) == 0) {
        return 0;
    }
    int index = 0;
    while (index < VERSION_NUMBERS - 1 && found[index] == lowest[index]) {
        index++;
    }
    return found[index] >= lowest[index];
}

static cJSON *read_said_version(const spisor_program_asked_place *place, const cli_quiet_answer *said, cJSON **refusal) {
    unsigned long numbers[VERSION_NUMBERS];
    size_t length = read_version(said->output, numbers);
    (void)place;
    if (said->exit_code != 0) {
        *refusal = spisor_program_said_failure(said, CLAUDE_BINARY " --version");
        return NULL;
    }
    if (length == 0) {
        const char *message = CLAUDE_BINARY " --version did not answer with a version";
        *refusal = cli_refusal(&message, 1, "look whether the `" CLAUDE_BINARY "` on your PATH is " CLAUDE_LABEL);
        return NULL;
    }
    said->output[length] = '\0';
    cJSON *version = cJSON_CreateObject();
    return whole_or_nothing(version,
                            cJSON_AddStringToObject(version, "version", said->output) != NULL &&
                                cJSON_AddBoolToObject(version, "isSupported", claude_is_supported(said->output)) != NULL);
}

static const char *const WORDS[] = {"--version", NULL};

const spisor_program_question CLAUDE_VERSION_QUESTION = {WORDS, VERSION_MILLISECONDS, read_said_version, 0, 0};
