#ifndef PAGES_PROGRAMS_H
#define PAGES_PROGRAMS_H

#include "pages/own.h"

/** @file What the pages start in the terminal, inside `chosen`, with the pages put away until it ended. */

/** Hands the terminal over; 0 where that is refused, which page then says, and nothing may be started. */
int pages_hand_over(claude_pages *pages, const char *page);

/**
 * Hands the terminal to Claude Code with words, an array of texts, and waits for its end: 1 with *exit_code set. 0 when it
 * was not started, which page then says.
 */
int pages_run_claude(claude_pages *pages, page_texts *texts, const char *page, const cJSON *words, int *exit_code);

/** pages_run_claude for a command as server_sign_in answers it, {executable, arguments}. */
int pages_run_command(claude_pages *pages, page_texts *texts, const char *page, const cJSON *command, int *exit_code);

/** Has what was said in the terminal stand until the user pressed a key. */
void pages_await_key(claude_pages *pages);

#endif
