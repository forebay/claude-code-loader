#ifndef PAGES_LIMIT_ROWS_H
#define PAGES_LIMIT_ROWS_H

#include "usage_limits.h"
#include "pages/texts.h"
#include "terminal/pages.h"

/** limit as a page shows it at now, called by its window. */
terminal_bar limit_bar(page_texts *texts, const usage_limit *limit, int64_t now);

/** The week of the login that answered last on the page that tells everything in short, nothing where no answer has told it. */
void tell_week(const terminal_writer *writer, page_texts *texts, const usage_limits *limits);

#endif
