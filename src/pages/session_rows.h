#ifndef PAGES_SESSION_ROWS_H
#define PAGES_SESSION_ROWS_H

#include "pages/own.h"

/** @file What the home page and the page of the sessions both say of the sessions Claude Code knows of now. */

/** Those it knows of, as sessions.h has them, also while they are asked again; NULL while that is not known. */
const cJSON *open_sessions(const claude_pages *pages);

/** The id of the row of session, NULL for one without an id of its own, which no key can name. */
const char *open_session_row(page_texts *texts, const cJSON *session);

int is_open_session_row(const char *row);

/** The session row stands for; NULL for none. */
const cJSON *open_session_of(const claude_pages *pages, const char *row);

const char *session_name(page_texts *texts, const cJSON *session);

/** The folder of session as the user writes it. */
const char *session_folder(const claude_pages *pages, page_texts *texts, const cJSON *session);

/** What a waiting session wants of the user, NULL for one that does not wait. */
const char *session_waits_for(page_texts *texts, const cJSON *session);

#endif
