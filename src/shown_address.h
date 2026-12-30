#ifndef SHOWN_ADDRESS_H
#define SHOWN_ADDRESS_H

/** @file The address of a marketplace as the user may be shown it: a key can stand in its user part,
 * its query, its fragment and, with a scheme, behind a `;` or a `&` in the last part of its path. */

/**
 * address without any of these, or that it cannot be read where it is not sure what they are; a folder of this computer
 * and `owner/repository` stay whole. Freed by the caller, NULL when memory runs out.
 */
char *shown_address(const char *address);

/**
 * Sets *shown to text, which somebody wrote about address, with shown_address in its place: freed by the caller, NULL where
 * text still repeats a part that is not shown, however that is encoded, or where it is not known which parts these are. 0
 * when memory runs out.
 */
int hide_in_text(const char *text, const char *address, char **shown);

#endif
