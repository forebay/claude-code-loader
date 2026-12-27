#include "pages/question.h"

#include "spisor/definition.h"

void page_ask(const claude_pages *pages, page_texts *texts, const runtime_pages_question *question, const char *yes) {
    const runtime_pages_definition *questions = pages->place->plugin_pages;
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    spisor_status status = questions->ask(questions->context, pages->writer, question, &why);
    if (status == SPISOR_OK) {
        status = questions->offer_answers(questions->context, pages->writer, "leave it", yes, &why);
    }
    texts->has_failed |= status != SPISOR_OK;
    questions->release_refusal(questions->context, &why);
}

uint32_t page_reply(const claude_pages *pages, const char *row, const char *key) {
    const runtime_pages_definition *questions = pages->place->plugin_pages;
    uint32_t answer = RUNTIME_PAGES_ANSWER_NONE;
    return questions->read_answer(questions->context, row, key, &answer) == SPISOR_OK ? answer : RUNTIME_PAGES_ANSWER_NONE;
}
