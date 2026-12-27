#ifndef ADDRESS_TEXT_H
#define ADDRESS_TEXT_H

#include "download/origin.h"

typedef enum address_kind { ADDRESS_WHOLE, ADDRESS_WITH_LOGIN, ADDRESS_UNREADABLE } address_kind;

/**
 * An address as the user may be told it. A key can stand in its path, its query and its user part, and anywhere in a text
 * that is no http or https address, so none of these is kept: `origin` is empty for ADDRESS_UNREADABLE.
 */
typedef struct read_address {
    address_kind kind;
    char origin[DOWNLOAD_ORIGIN_TEXT_SIZE];
    int has_path;
} read_address;

/** Whether text begins with scheme, in small letters, in letters of either size. */
int begins_with_scheme(const char *text, const char *scheme);

/** Reads text; 0 when memory runs out. ADDRESS_WITH_LOGIN is one that would be whole without its user part. */
int address_read(const char *text, read_address *address);

/** Whether first and other lead a request to one place: the same origin, and the same path but for a `/` at its end. */
int is_same_address(const char *first, const char *other);

/** Whether both name this computer, however each spells it, and the same port of it. */
int is_same_port_here(const char *first, const char *other);

#endif
