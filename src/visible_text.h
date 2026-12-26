#ifndef VISIBLE_TEXT_H
#define VISIBLE_TEXT_H

/**
 * A copy of text, UTF-8, with every character that is not seen, breaks the line or turns the text round written as its
 * number, such as `<U+000A>`, for a text somebody else wrote and the user agrees to; freed, NULL when memory runs out.
 */
char *visible_text(const char *text);

#endif
