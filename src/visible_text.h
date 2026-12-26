#ifndef VISIBLE_TEXT_H
#define VISIBLE_TEXT_H

#include "cJSON.h"

/**
 * A copy of text, UTF-8, with every character that is not seen, breaks the line or turns the text round written as its
 * number, such as `<U+000A>`, for a text somebody else wrote and the user agrees to; freed, NULL when memory runs out.
 */
char *visible_text(const char *text);

/** Adds visible_text of text to object under name, null for NULL; 0 when memory runs out. */
int add_visible(cJSON *object, const char *name, const char *text);

#endif
