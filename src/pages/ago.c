#include "pages/ago.h"

#include <stdio.h>

#define MINUTE INT64_C(60000)
#define HOUR (60 * MINUTE)
#define DAY (24 * HOUR)

void ago_said(char text[AGO_SIZE], int64_t moment, int64_t now) {
    int64_t passed = now - moment;
    int64_t unit = passed >= DAY ? DAY : passed >= HOUR ? HOUR : MINUTE;
    const char *name = unit == DAY ? "day" : unit == HOUR ? "hour" : "minute";
    long long count = (long long)(passed / unit);
    if (passed < MINUTE) {
        snprintf(text, AGO_SIZE, "just now");
        return;
    }
    snprintf(text, AGO_SIZE, "%lld %s%s ago", count, name, count == 1 ? "" : "s");
}
