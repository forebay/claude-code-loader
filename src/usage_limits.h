#ifndef USAGE_LIMITS_H
#define USAGE_LIMITS_H

#include <stddef.h>
#include <stdint.h>

#include "forebay/routing.h"

/**
 * @file
 * How much of its limits the user's own login has used, in Anthropic's own words on the last answer that came through the front
 * door, as that keeps them. Nobody is asked for them.
 */

/** The window that `/usage` calls the current week. */
#define LIMIT_WEEK "7d"

#define MOST_LIMITS 20

/** What the record tells. */
typedef enum limits_state {
    LIMITS_UNREADABLE = 0,
    /** It is no record any more, and the next answer writes it anew. */
    LIMITS_DAMAGED,
    /** It is whole, and in a format this forebay does not know. */
    LIMITS_OF_ANOTHER_VERSION,
    /** No answer has told a limit yet. */
    LIMITS_UNKNOWN,
    LIMITS_TOLD
} limits_state;

typedef enum limit_telling {
    LIMIT_UNTOLD = 0,
    LIMIT_TOLD,
    /** Something was told that is not of the form known here. */
    LIMIT_NOT_UNDERSTOOD
} limit_telling;

typedef struct usage_limit {
    /** The window as Anthropic names it, NULL for the week of one model, which comes without the model's name. */
    char *window;
    /** When what is used was told, in milliseconds since 1970. */
    int64_t told_at;
    limit_telling used_telling;
    /** 1 for all of it. */
    double used;
    /** When it begins anew, in milliseconds since 1970. */
    limit_telling renewal_telling;
    int64_t renewed_at;
} usage_limit;

typedef struct usage_limits {
    limits_state state;
    usage_limit *list;
    size_t count;
    /** Whether more were told than MOST_LIMITS, of which the first are here. */
    int is_cut;
} usage_limits;

/** Reads what the front door keeps in record_file; 0 when memory runs out. For usage_limits_end whatever comes back. */
int usage_limits_read(const forebay_routing_definition *flow, const char *record_file, usage_limits *limits);

void usage_limits_end(usage_limits *limits);

/** The limit of the window called name; NULL where none was told. */
const usage_limit *usage_limit_of(const usage_limits *limits, const char *name);

/** How many units a window named as `7d` or `5h` has, with 'd' or 'h' in *unit; 0 for another name. */
int usage_window_units(const char *window, char *unit);

/** Whether the end that was told of limit came by now, after what is used was told. */
int was_usage_limit_renewed(const usage_limit *limit, int64_t now);

/** Whether limit was told so long after now that a clock was set since, by the ten minutes of forebay's keep_headers. */
int is_usage_limit_ahead(const usage_limit *limit, int64_t now);

/**
 * Whether limit has begun anew by now, by that or by its window's length, so that what is known is not of the present. Where
 * neither is known it is out of date after a day.
 */
int is_usage_limit_over(const usage_limit *limit, int64_t now);

#endif
