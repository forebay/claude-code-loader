#ifndef PAGES_TEXTS_H
#define PAGES_TEXTS_H

#include "cJSON.h"

/** The texts a page is told with, which live until it was told; `has_failed` once memory ran out for one of them. */
typedef struct page_texts {
    cJSON *kept;
    int has_failed;
} page_texts;

/** Takes text, an allocated one, to free it at the end; the empty text for NULL, which counts as a failure. */
const char *page_text_taken(page_texts *texts, char *text);

/** text with what is not seen of it made visible (visible_text.h); the empty text for NULL. */
const char *page_text_visible(page_texts *texts, const char *text);

/** page_text_taken of a text that may be NULL without a failure, which *is_out_of_memory tells; NULL then. */
const char *page_text_if_any(page_texts *texts, char *text, int is_out_of_memory);

/** The parts up to NULL, one after another. */
const char *page_text_joined(page_texts *texts, ...);

/** text with its first letter as a capital, or as a small one. */
const char *page_text_begun_large(page_texts *texts, const char *text);
const char *page_text_begun_small(page_texts *texts, const char *text);

/** What a page says of refusal, a {message, fix}: both as sentences, without what it says of a launch. */
const char *page_text_of_refusal(page_texts *texts, const cJSON *refusal);

/** The item of list, an array of objects, that holds value under name; NULL for none. */
const cJSON *item_called(const cJSON *list, const char *name, const char *value);

/** Whether item holds a text under name that no item before it in its list does, so that it can name a row. */
int is_first_called(const cJSON *item, const char *name);

void page_texts_end(page_texts *texts);

#endif
