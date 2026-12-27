#ifndef PAGES_LOGIN_WORDS_H
#define PAGES_LOGIN_WORDS_H

#include "model_words.h"
#include "pages/own.h"

/** @file What the pages call what Claude Code signs in with (login_method.h). */

/** What answers for the models given to the user's own login; a Claude login where nothing does, since one is asked for then. */
model_login login_words(const page_facts *facts, page_texts *texts);

/** What of a sentence tells what is signed in with and what sets it, until being the day a Claude login ends, NULL for none. */
const char *login_sentence(const claude_pages *pages, page_texts *texts, const char *until);

/** The service Claude Code asks in place of Anthropic; NULL for none. */
const char *login_service(const page_facts *facts, page_texts *texts);

#endif
