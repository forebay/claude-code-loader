#include <string.h>

#include "cli/output.h"
#include "cli/words.h"
#include "hook.h"
#include "hook_events.h"
#include "loader_id.h"
#include "open.h"
#include "program/program.h"
#include "register.h"
#include "spisor/json_allocation.h"

#if defined(_WIN32)
#include <wchar.h>

#include "cli/arguments.h"
#endif

static int answer_install(spisor_program *program) {
    cJSON *refusal = NULL;
    if (claude_register(program, &refusal)) {
        return CLI_EXIT_DONE;
    }
    spisor_program_refuse(program, refusal);
    return cli_refuse(refusal);
}

static int answer_user(spisor_program *program, int count, char **words) {
    if (count > 0 && strcmp(words[0], OPEN_WORD) == 0) {
        return claude_open(program, count - 1, words + 1);
    }
    return cli_misuse(LOADER_ID " has no such word");
}

static int run(int count, char **arguments) {
    static const cli_program SPEAKER = {LOADER_ID, NULL, NULL};
    spisor_program *program = NULL;
    cJSON *refusal = NULL;
    cli_speak_for(&SPEAKER);
    if (count > 1 && strcmp(arguments[1], HOOK_WORD) == 0) {
        claude_hook(count - 2, arguments + 2);
        return CLI_EXIT_DONE;
    }
    if (!spisor_program_open(&program, count - 1, arguments + 1, &refusal)) {
        return cli_refuse(refusal);
    }
    int code = spisor_program_is_registering(program) ? answer_install(program)
                                                      : answer_user(program, count - 1, arguments + 1);
    spisor_program_close(program);
    return code;
}

#if defined(_WIN32)

int wmain(int count, wchar_t **wide) {
    spisor_json_use_library_allocator();
    char **arguments = cli_utf8_arguments(count, wide);
    int code = arguments == NULL ? CLI_EXIT_MISUSED : run(count, arguments);
    cli_free_arguments(arguments, count);
    return code;
}

#else

int main(int count, char **arguments) {
    spisor_json_use_library_allocator();
    return run(count, arguments);
}

#endif
