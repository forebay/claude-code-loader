#include "open.h"

#include <string.h>

#include "claude.h"
#include "cli/output.h"
#include "cli/words.h"
#include "current_folder.h"
#include "launch.h"
#include "open_pages.h"
#include "pages/claude_pages.h"
#include "spisor/allocation.h"
#include "text.h"

#define END_OF_WORDS "--"
#define LOADER_WORD "loader"
#define ACTION_WORD "action"

/** Starts Claude Code with words, an array of texts. */
static int launch_with(spisor_program *program, const cJSON *words) {
    int count = cJSON_GetArraySize(words);
    char **arguments = spisor_memory_allocate_zeroed((size_t)count + 1, sizeof *arguments);
    int is_ready = arguments != NULL;
    for (int index = 0; is_ready && index < count; index++) {
        arguments[index] = cJSON_GetArrayItem(words, index)->valuestring;
    }
    int code = is_ready ? claude_launch(program, count, arguments) : cli_refuse(NULL);
    spisor_memory_release(arguments);
    return code;
}

/** What becomes of pages that were shown. */
static int follow(spisor_program *program, pages_ending *ending) {
    cJSON *refusal = NULL;
    int code = ending->code;
    if (ending->words != NULL) {
        int is_there = ending->folder == NULL || enter_folder(ending->folder, &refusal);
        code = is_there ? launch_with(program, ending->words) : cli_refuse_printably(refusal);
    }
    pages_ending_free(ending);
    return code;
}

/** Says that the pages do not come and why, refusal, which is freed. */
static void say_without_pages(spisor_program *program, cJSON *refusal) {
    const char *message = json_text(refusal, "message");
    const char *fix = json_text(refusal, "fix");
    const char *parts[] = {"the pages of cc cannot be shown, so " CLAUDE_LABEL " starts without them: ",
                           message == NULL ? "out of memory" : message, fix == NULL ? "" : "; ", fix == NULL ? "" : fix};
    char *text = spisor_joined_text(parts, sizeof parts / sizeof *parts);
    spisor_program_say(program, text == NULL ? parts[0] : text, NULL);
    spisor_memory_release(text);
    cJSON_Delete(refusal);
}

/** `cc` alone: the pages, or Claude Code where they cannot be shown. */
static int open_home(spisor_program *program) {
    pages_ending ending;
    cJSON *refusal = NULL;
    spisor_program_pages_outcome outcome = claude_show_pages(program, HOME_PAGE, &ending, &refusal);
    if (outcome == SPISOR_PROGRAM_PAGES_SHOWN) {
        return follow(program, &ending);
    }
    if (outcome == SPISOR_PROGRAM_PAGES_FAILED) {
        say_without_pages(program, refusal);
    }
    return claude_launch(program, 0, NULL);
}

static int open_page(spisor_program *program, const char *page) {
    pages_ending ending;
    cJSON *refusal = NULL;
    spisor_program_pages_outcome outcome = claude_show_pages(program, page, &ending, &refusal);
    return outcome == SPISOR_PROGRAM_PAGES_SHOWN    ? follow(program, &ending)
           : outcome == SPISOR_PROGRAM_PAGES_FAILED ? cli_refuse_printably(refusal)
                                     : cli_misuse(LOADER_WORD " shows pages, which needs a terminal that can be drawn on and a "
                                                              "library that draws");
}

/** The page word stands for, NULL for none. */
static const char *page_of_word(const char *word) {
    static const struct {
        const char *word;
        const char *page;
    } PAGES[] = {{"models", MODELS_PAGE},
                 {"sessions", SESSIONS_PAGE},
                 {"providers", PROVIDER_PAGES "providers"},
                 {"accounts", PROVIDER_PAGES "accounts"},
                 {"plugins", PLUGIN_PAGES "plugins"}};
    for (size_t index = 0; index < sizeof PAGES / sizeof *PAGES; index++) {
        if (strcmp(PAGES[index].word, word) == 0) {
            return PAGES[index].page;
        }
    }
    return NULL;
}

/** @implNote What was typed is not repeated, since it may be a secret. */
static int run_loader_words(spisor_program *program, int count, char **words) {
    if (count == 0) {
        return open_page(program, HOME_PAGE);
    }
    if (strcmp(words[0], ACTION_WORD) == 0) {
        return spisor_program_action(program, count - 1, words + 1);
    }
    const char *page = count == 1 ? page_of_word(words[0]) : NULL;
    return page != NULL ? open_page(program, page)
                        : cli_misuse(LOADER_WORD " takes models, sessions, providers, accounts, plugins, or " ACTION_WORD
                                                 " with a plugin and its action");
}

int claude_open(spisor_program *program, int count, char **words) {
    if (count == 0) {
        return open_home(program);
    }
    if (strcmp(words[0], END_OF_WORDS) == 0) {
        return claude_launch(program, count - 1, words + 1);
    }
    if (strcmp(words[0], LOADER_WORD) == 0) {
        return run_loader_words(program, count - 1, words + 1);
    }
    return claude_launch(program, count, words);
}
