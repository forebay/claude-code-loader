#include "pages/limit_rows.h"

#include <stdio.h>
#include <string.h>

#include "now.h"
#include "pages/ago.h"
#include "spisor/definition.h"

#define WHOLE 1000
/** The share from which on the bar warns. */
#define NEARLY_ALL 0.9
#define COUNT_SIZE 32

static const char *window_said(page_texts *texts, const char *window) {
    char said[COUNT_SIZE];
    char unit = '\0';
    int count = window == NULL ? 0 : usage_window_units(window, &unit);
    if (window == NULL) {
        return "One model, a week";
    }
    if (strcmp(window, LIMIT_WEEK) == 0) {
        return "Week";
    }
    if (count == 0) {
        return page_text_visible(texts, window);
    }
    snprintf(said, sizeof said, "%d %s%s", count, unit == 'd' ? "day" : "hour", count == 1 ? "" : "s");
    return page_text_joined(texts, said, NULL);
}

/** The time of day alone for a moment of today. */
static void told_time_said(char text[MOMENT_SIZE], int64_t moment, int64_t now) {
    char time[MOMENT_SIZE];
    char today[MOMENT_SIZE + sizeof "today "];
    time_said(time, moment);
    moment_said(text, moment, now);
    snprintf(today, sizeof today, "today %s", time);
    if (strcmp(text, today) == 0) {
        snprintf(text, MOMENT_SIZE, "%s", time);
    }
}

static const char *over_said(page_texts *texts, const usage_limit *limit, int64_t now) {
    char moment[MOMENT_SIZE];
    int is_end_known = was_usage_limit_renewed(limit, now);
    moment_said(moment, is_end_known ? limit->renewed_at : limit->told_at, now);
    return is_end_known ? page_text_joined(texts, "new since ", moment, ", no number came since", NULL)
                        : page_text_joined(texts, "the last number, of ", moment, ", is out of date", NULL);
}

static const char *renewal_said(page_texts *texts, const usage_limit *limit, int64_t now) {
    char moment[MOMENT_SIZE];
    if (limit->renewal_telling == LIMIT_NOT_UNDERSTOOD) {
        return "when it is new again was told in a form cc does not know";
    }
    if (limit->renewal_telling == LIMIT_UNTOLD || limit->renewed_at <= now) {
        return "when it is new again was not told";
    }
    coming_said(moment, limit->renewed_at, now);
    return page_text_joined(texts, "new ", moment, NULL);
}

static const char *used_said(page_texts *texts, const usage_limit *limit, int64_t now) {
    char told[MOMENT_SIZE];
    char beyond[COUNT_SIZE] = "";
    told_time_said(told, limit->told_at, now);
    if (limit->used_telling != LIMIT_TOLD) {
        return page_text_joined(texts, "told in a form cc does not know, as of ", told, NULL);
    }
    if (limit->used > 1) {
        snprintf(beyond, sizeof beyond, "%.0f %% used, ", limit->used * 100);
    }
    return page_text_joined(texts, beyond, "as of ", told, ", ", renewal_said(texts, limit, now), NULL);
}

/** Only nothing is told as nothing, and only all of it as all. */
static uint32_t thousandths_of(double used) {
    uint32_t rounded = (uint32_t)(used * WHOLE + 0.5);
    if (used <= 0 || used >= 1) {
        return used <= 0 ? 0 : WHOLE;
    }
    return rounded == 0 ? 1 : rounded == WHOLE ? WHOLE - 1 : rounded;
}

terminal_bar limit_bar(page_texts *texts, const usage_limit *limit, int64_t now) {
    terminal_bar bar = SPISOR_INIT(terminal_bar);
    int is_over = is_usage_limit_over(limit, now);
    int is_ahead = is_usage_limit_ahead(limit, now);
    bar.label = window_said(texts, limit->window);
    bar.is_known = !is_over && !is_ahead && limit->used_telling == LIMIT_TOLD;
    bar.thousandths = bar.is_known ? thousandths_of(limit->used) : 0;
    bar.role = bar.is_known && limit->used >= NEARLY_ALL ? TERMINAL_ROLE_WARNING_TEXT : TERMINAL_ROLE_ACCENT_TEXT;
    bar.detail = is_ahead  ? "told at a time that is still to come, so not known"
                 : is_over ? over_said(texts, limit, now)
                           : used_said(texts, limit, now);
    return bar;
}

void tell_week(const terminal_writer *writer, page_texts *texts, const usage_limits *limits) {
    const usage_limit *week = usage_limit_of(limits, LIMIT_WEEK);
    terminal_bar bar = SPISOR_INIT(terminal_bar);
    if (week == NULL && (limits->state == LIMITS_UNKNOWN || limits->state == LIMITS_TOLD)) {
        return;
    }
    if (week != NULL) {
        bar = limit_bar(texts, week, now_milliseconds());
        bar.detail = page_text_joined(texts, "the login that answered last: ", bar.detail, NULL);
    } else {
        bar.label = window_said(texts, LIMIT_WEEK);
        bar.role = TERMINAL_ROLE_ACCENT_TEXT;
        bar.detail = "the kept numbers cannot be read";
    }
    writer->bar(writer->context, &bar);
}
