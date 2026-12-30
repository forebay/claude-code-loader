#include "pages/programs.h"

#include "cli/child.h"
#include "cli/run_command.h"
#include "nothing_started.h"
#include "text.h"

int pages_hand_over(claude_pages *pages, const char *page) {
    if (pages->writer->hand_over(pages->writer->context) == SPISOR_OK) {
        return 1;
    }
    pages_set_news(pages, page, "The terminal could not be handed over" NOTHING_STARTED ".", TERMINAL_ROLE_DANGER_TEXT);
    return 0;
}

int pages_run_claude(claude_pages *pages, page_texts *texts, const char *page, const cJSON *words, int *exit_code) {
    cJSON *refusal = NULL;
    if (!pages_hand_over(pages, page)) {
        return 0;
    }
    int has_run = cli_run_command(pages->facts.binary, words, pages->place->session->environment, NULL, exit_code, &refusal);
    if (!has_run) {
        pages_set_refusal(pages, texts, page, refusal);
    }
    cJSON_Delete(refusal);
    return has_run;
}

int pages_run_command(claude_pages *pages, page_texts *texts, const char *page, const cJSON *command, int *exit_code) {
    cJSON *refusal = NULL;
    if (!pages_hand_over(pages, page)) {
        return 0;
    }
    int has_run = cli_run_child(json_text(command, "executable"), member(command, "arguments"), pages->place->session->environment, NULL,
                                NULL, exit_code, &refusal);
    if (!has_run) {
        pages_set_refusal(pages, texts, page, refusal);
    }
    cJSON_Delete(refusal);
    return has_run;
}

void pages_await_key(claude_pages *pages) {
    pages->writer->await_key(pages->writer->context, "Press a key to go back to cc.");
}
