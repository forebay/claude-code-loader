#ifndef NOW_H
#define NOW_H

#include <stdint.h>

/** The time of the clock on the wall, in milliseconds since 1970. */
int64_t now_milliseconds(void);

#endif
