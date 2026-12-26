#ifndef ADDRESS_TEXT_H
#define ADDRESS_TEXT_H

/** Whether first and other lead a request to one place: the same origin, and the same path but for a `/` at its end. */
int is_same_address(const char *first, const char *other);

/**
 * address as the user may be told it, freed by the caller: without its user part, query and fragment, where a key may
 * sit; NULL when memory runs out. Where an `@` leaves open which part is which, everything it may belong to is left out.
 */
char *shown_address(const char *address);

#endif
