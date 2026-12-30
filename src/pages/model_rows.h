#ifndef PAGES_MODEL_ROWS_H
#define PAGES_MODEL_ROWS_H

#include "pages/facts.h"
#include "pages/texts.h"

/** @file What the home page and the page of the models both say of a slot, one of `slots` in what model_choices answers. */

/** What the id of the row that heads a slot begins with, before the name of the slot. */
#define MODEL_SLOT_ROW "slot/"

#define MODEL_ROW_UNKNOWN "not known"

/** The id of the row that heads slot. */
const char *model_row_id(page_texts *texts, const cJSON *slot);

int is_model_row(const char *id);

/** Who answers slot, without a verb, the user's own login being called login; MODEL_ROW_UNKNOWN where that login may be there. */
const char *model_row_answerer(const page_facts *facts, const cJSON *slot, const char *login);

/** Whether nobody was found who answers slot, while a login may stand in what cannot be read. */
int is_model_row_unknown(const page_facts *facts, const cJSON *slot);

/** The first model chosen for slot that nobody offers any more; NULL for none. */
const char *model_row_gone(const cJSON *slot);

/** Whether slot is answered in place of a model that is gone. */
int is_model_row_replaced(const cJSON *slot);

/** What stands beneath the page while the cursor is on slot. */
const char *model_row_about(const page_facts *facts, page_texts *texts, const cJSON *slot);

#endif
