#ifndef PAGES_MODEL_ROWS_H
#define PAGES_MODEL_ROWS_H

#include "pages/facts.h"
#include "pages/texts.h"

/** @file What the home page and the page of the models both say of a slot, one of `slots` in what model_choices answers. */

/** The id of the row that heads slot. */
const char *model_row_id(page_texts *texts, const cJSON *slot);

int is_model_row(const char *id);

/** Who answers slot, without a verb. */
const char *model_row_answerer(const cJSON *slot);

/** The first model chosen for slot that nobody offers any more; NULL for none. */
const char *model_row_gone(const cJSON *slot);

/** What stands beneath the page while the cursor is on slot. */
const char *model_row_about(const page_facts *facts, page_texts *texts, const cJSON *slot);

#endif
