#ifndef PAGES_CLAUDE_STATE_H
#define PAGES_CLAUDE_STATE_H

#include "pages/own.h"

/** @file What the home page tells of Claude Code itself: its version and its login, and the way to sign in. */

/** What stands for an answer that is not there yet, and for one that failed; `r` is the key that asks again on each page. */
#define PAGE_ASKING "asking"
#define PAGE_NO_ANSWER "no answer, r asks again"
#define PAGE_AGAIN_SAID "Press r to ask it again."

/** Its name with its version, or with what stands for one. */
const char *claude_version_said(const claude_pages *pages, page_texts *texts);

/** Whether there is a Claude login and until when, what is signed in with in place of one, or what stands for that. */
const char *claude_login_said(const claude_pages *pages, page_texts *texts);

/** Why neither its version nor its login is known, NULL where nothing failed. */
const char *claude_silence_said(const claude_pages *pages, page_texts *texts);

/** What stands in place of an answer to question that is not known. */
const char *claude_absence_said(const claude_pages *pages, page_question question);

/** What a page of the answer to question says at its edge: from when it is, or that it is asked. */
const char *claude_asked_said(const claude_pages *pages, page_texts *texts, page_question question);

/** Whether nothing may be signed in with: Claude Code says so, or what the files know says so and it can still be asked. */
int is_claude_signed_out(const claude_pages *pages);

/** Whether it is known how to. */
int can_sign_in_to_claude(const claude_pages *pages);

/** Signs in to Claude Code in the terminal. 0 when that was not started, which the home page then says. */
int sign_in_to_claude(claude_pages *pages, page_texts *texts);

#endif
