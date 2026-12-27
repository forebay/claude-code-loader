#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "pages/ago.h"

#include <stdio.h>
#include <time.h>

#define MINUTE INT64_C(60000)
#define HOUR (60 * MINUTE)
#define DAY (24 * HOUR)
#define WEEK (7 * DAY)

static const char *const MONTHS[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
static const char *const WEEK_DAYS[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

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

static int local_time(int64_t moment, struct tm *local) {
    time_t seconds = (time_t)(moment / 1000);
#if defined(_WIN32)
    return localtime_s(local, &seconds) == 0;
#else
    return localtime_r(&seconds, local) != NULL;
#endif
}

void time_said(char text[MOMENT_SIZE], int64_t moment) {
    struct tm local;
    text[0] = '\0';
    if (local_time(moment, &local)) {
        snprintf(text, MOMENT_SIZE, "%02d:%02d", local.tm_hour, local.tm_min);
    }
}

void moment_said(char text[MOMENT_SIZE], int64_t moment, int64_t now) {
    struct tm then;
    struct tm today;
    text[0] = '\0';
    if (!local_time(moment, &then) || !local_time(now, &today)) {
        return;
    }
    int is_today = then.tm_year == today.tm_year && then.tm_yday == today.tm_yday;
    int is_recent = moment <= now && now - moment < WEEK - DAY;
    if (is_today || is_recent) {
        snprintf(text, MOMENT_SIZE, "%s %02d:%02d", is_today ? "today" : WEEK_DAYS[then.tm_wday], then.tm_hour, then.tm_min);
    } else {
        snprintf(text, MOMENT_SIZE, "%s %d", MONTHS[then.tm_mon], then.tm_mday);
    }
}

static int days_in(int year) {
    return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0 ? 366 : 365;
}

/** How many midnights lie between one and other, which is not before it; a year at most is counted. */
static int days_between(const struct tm *one, const struct tm *other) {
    int days = other->tm_yday - one->tm_yday;
    return one->tm_year == other->tm_year ? days : days + days_in(one->tm_year + 1900) * (other->tm_year - one->tm_year);
}

void coming_said(char text[MOMENT_SIZE], int64_t moment, int64_t now) {
    struct tm then;
    struct tm today;
    char time[MOMENT_SIZE];
    text[0] = '\0';
    if (!local_time(moment, &then) || !local_time(now, &today)) {
        return;
    }
    int days = days_between(&today, &then);
    time_said(time, moment);
    if (days == 0 || days == 1) {
        snprintf(text, MOMENT_SIZE, "%sat %.5s", days == 0 ? "" : "tomorrow ", time);
    } else if (days > 1 && days < 7) {
        snprintf(text, MOMENT_SIZE, "on %s %.5s", WEEK_DAYS[then.tm_wday], time);
    } else {
        snprintf(text, MOMENT_SIZE, "on %s %d at %.5s", MONTHS[then.tm_mon], then.tm_mday, time);
    }
}

int day_said(char text[DAY_SIZE], const char *moment) {
    int year = 0;
    int month = 0;
    int day = 0;
    if (sscanf(moment, "%4d-%2d-%2d", &year, &month, &day) != 3 || month < 1 || month > 12 || day < 1 || day > 31) {
        return 0;
    }
    snprintf(text, DAY_SIZE, "%s %d", MONTHS[month - 1], day);
    return 1;
}
