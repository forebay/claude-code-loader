#ifndef TEXT_H
#define TEXT_H

#include <stddef.h>

#include "cJSON.h"

const cJSON *member(const cJSON *object, const char *name);

/** The text object holds under name, NULL for none. */
const char *json_text(const cJSON *object, const char *name);

/** Whether text is NULL or nothing but space. */
int is_blank(const char *text);

/** text, NULL when it is empty too. */
const char *filled_text(const char *text);

/** Whether list, an array of texts, holds text. */
int holds_text(const cJSON *list, const char *text);

/** Adds text to list, an array of texts; 0 when memory runs out. */
int add_text_to(cJSON *list, const char *text);

/** Adds text to object under name, null for NULL; 0 when memory runs out. */
int add_optional_text(cJSON *object, const char *name, const char *text);

/** The parts one after another, freed by the caller; NULL when memory runs out. */
char *joined_text(const char *const *parts, size_t count);

/**
 * Whether text can be handed to a program whole in a variable or a header: not empty, no space at either end, no control
 * character and none that is not seen but changes what is.
 */
int is_sendable_text(const char *text);

#endif
