#ifndef PAGES_AGO_H
#define PAGES_AGO_H

#include <stddef.h>
#include <stdint.h>

#define AGO_SIZE 48

/** Writes how long before now the moment was, both in milliseconds, in the largest unit it fills: `20 minutes ago`. */
void ago_said(char text[AGO_SIZE], int64_t moment, int64_t now);

#define MOMENT_SIZE 32

/** Writes the time of day of the moment, in milliseconds, where the user is: `14:02`; an empty text where that is not known. */
void time_said(char text[MOMENT_SIZE], int64_t moment);

/** Writes when the moment was, seen from now: `today 09:10`, `Thu 18:20` in the last days, else `Dec 19`; empty as time_said. */
void moment_said(char text[MOMENT_SIZE], int64_t moment, int64_t now);

/**
 * Writes when a moment that comes is, seen from now: `at 23:50` today, `tomorrow at 00:10`, `on Thu 09:00` in the days before that
 * day comes a second time, else `on Jan 3 at 09:00`; empty as time_said.
 */
void coming_said(char text[MOMENT_SIZE], int64_t moment, int64_t now);

#define DAY_SIZE 16

/** Writes the day an ISO 8601 moment names, without its year: `Jan 14`; 0 for a text that is none. */
int day_said(char text[DAY_SIZE], const char *moment);

#endif
