#include "open.h"

#include <string.h>

#include "cli/output.h"
#include "cli/words.h"
#include "launch.h"

#define END_OF_WORDS "--"
#define LOADER_WORD "loader"
#define ACTION_WORD "action"

/** @implNote What was typed is not repeated, since it may be a secret. */
static int run_loader_words(spisor_program *program, int count, char **words) {
    if (count > 0 && strcmp(words[0], ACTION_WORD) == 0) {
        return spisor_program_action(program, count - 1, words + 1);
    }
    return cli_misuse(LOADER_WORD " takes " ACTION_WORD " with a plugin and its action");
}

int claude_open(spisor_program *program, int count, char **words) {
    if (count > 0 && strcmp(words[0], END_OF_WORDS) == 0) {
        return claude_launch(program, count - 1, words + 1);
    }
    if (count > 0 && strcmp(words[0], LOADER_WORD) == 0) {
        return run_loader_words(program, count - 1, words + 1);
    }
    return claude_launch(program, count, words);
}
