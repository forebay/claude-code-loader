#ifndef PAGES_AGO_H
#define PAGES_AGO_H

#include <stddef.h>
#include <stdint.h>

#define AGO_SIZE 48

/** Writes how long before now the moment was, both in milliseconds, in the largest unit it fills: `20 minutes ago`. */
void ago_said(char text[AGO_SIZE], int64_t moment, int64_t now);

#define DAY_SIZE 16

/** Writes the day an ISO 8601 moment names, without its year: `Jan 14`; 0 for a text that is none. */
int day_said(char text[DAY_SIZE], const char *moment);

#endif
