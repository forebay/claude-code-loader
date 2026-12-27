#ifndef PAGES_QUESTION_H
#define PAGES_QUESTION_H

#include "pages/own.h"

/** @file A page that is one question with a no and a yes, whose cursor begins on the no. */

/** Asks question on the page that is told, with yes saying what a yes does. */
void page_ask(const claude_pages *pages, page_texts *texts, const runtime_pages_question *question, const char *yes);

/** The RUNTIME_PAGES_ANSWER_ that key on row gives. */
uint32_t page_reply(const claude_pages *pages, const char *row, const char *key);

#endif
