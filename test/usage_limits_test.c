#if !defined(_WIN32)
#define _XOPEN_SOURCE 700
#endif

#define MODEL_SCENE_FOLDER "limits"
#include "pages_scene.h"

#include <stdlib.h>
#include <time.h>

#include "usage_limits.h"
#include "pages/limit_rows.h"

/**
 * @file
 * What the front door kept of the limits, written by the real forebay.flow, and the words for it at fixed moments of a fixed
 * place: 2026-12-27 is a Sunday.
 */

#if defined(_WIN32)
#include <direct.h>
#define REMOVE_FOLDER _rmdir
#else
#define REMOVE_FOLDER rmdir
#endif

#define UNKNOWN_BAR (-1)

static usage_limits limits;

static void live_in(const char *zone) {
#if defined(_WIN32)
    _putenv_s("TZ", zone);
    _tzset();
#else
    setenv("TZ", zone, 1);
    tzset();
#endif
}

/** A time of a day counted from 2026-12-27, in seconds since 1970, by the clock of Greenwich. */
static int64_t at(int day, int hour, int minute) {
    return INT64_C(1798329600) + day * INT64_C(86400) + hour * 3600 + minute * 60;
}

static const char *second_said(int64_t second) {
    static char text[32];
    snprintf(text, sizeof text, "%lld", (long long)second);
    return text;
}

static void read_limits(void) {
    usage_limits_end(&limits);
    CHECK(usage_limits_read(forebay_routing_definition_of(), LIMITS_RECORD, &limits));
}

static void read_kept(const forebay_pair *headers, size_t count, int64_t second) {
    remove_scene_file(SETTINGS_FOLDER, "limits.json");
    keep_limits(headers, count, (double)second * 1000);
    read_limits();
}

static void expect_bar(const usage_limit *limit, const char *label, int64_t second, int thousandths, const char *detail) {
    page_texts texts = {NULL, 0};
    CHECK(limit != NULL);
    if (limit != NULL) {
        terminal_bar bar = limit_bar(&texts, limit, second * 1000);
        check_text(bar.label, label, "what the limit is called");
        check_text(bar.detail, detail, "what is said beside it");
        CHECK((bar.is_known ? (int)bar.thousandths : UNKNOWN_BAR) == thousandths);
    }
    page_texts_end(&texts);
}

static void a_week_is_told_with_its_time_and_its_end(void) {
    const struct {
        int64_t told;
        int64_t renewed;
        int64_t now;
        const char *used;
        int thousandths;
        const char *detail;
    } CASES[] = {
        {at(0, 14, 2), at(4, 9, 0), at(0, 14, 10), "0.62", 620, "as of 14:02, new on Thu 09:00"},
        {at(0, 14, 2), at(4, 9, 0), at(0, 14, 10), "0", 0, "as of 14:02, new on Thu 09:00"},
        {at(0, 14, 2), at(4, 9, 0), at(0, 14, 10), "0.0004", 1, "as of 14:02, new on Thu 09:00"},
        {at(0, 14, 2), at(4, 9, 0), at(0, 14, 10), "0.9999", 999, "as of 14:02, new on Thu 09:00"},
        {at(0, 14, 2), at(4, 9, 0), at(0, 14, 10), "1.05", 1000, "105 % used, as of 14:02, new on Thu 09:00"},
        {at(0, 23, 58), at(1, 0, 10), at(1, 0, 5), "0.62", 620, "as of Sun 23:58, new at 00:10"},
        {at(0, 23, 49), at(1, 0, 10), at(0, 23, 50), "0.62", 620, "as of 23:49, new tomorrow at 00:10"},
        {at(0, 0, 0), at(6, 23, 59), at(0, 0, 0), "0.62", 620, "as of 00:00, new on Sat 23:59"},
        {at(0, 14, 2), at(7, 13, 0), at(0, 14, 10), "0.62", 620, "as of 14:02, new on Jan 3 at 13:00"},
        {at(4, 23, 0), at(5, 1, 0), at(4, 23, 30), "0.62", 620, "as of 23:00, new tomorrow at 01:00"},
        {at(0, 14, 2), at(4, 9, 0), at(4, 8, 59), "0.62", 620, "as of Sun 14:02, new at 09:00"},
        {at(0, 14, 2), at(4, 9, 0), at(4, 9, 0), "0.62", UNKNOWN_BAR, "new since today 09:00, no number came since"},
        {at(0, 14, 2), at(4, 9, 0), at(5, 0, 1), "0.62", UNKNOWN_BAR, "new since Thu 09:00, no number came since"},
        {at(0, 14, 2), at(4, 9, 0), at(30, 0, 0), "0.62", UNKNOWN_BAR, "new since Dec 31, no number came since"},
        {at(0, 14, 2), at(0, 9, 0), at(0, 14, 10), "0.62", 620, "as of 14:02, when it is new again was not told"},
    };
    live_in("UTC0");
    for (size_t index = 0; index < sizeof CASES / sizeof *CASES; index++) {
        const forebay_pair headers[] = {{WEEK_HEADER "utilization", CASES[index].used},
                                        {WEEK_HEADER "reset", second_said(CASES[index].renewed)}};
        read_kept(headers, 2, CASES[index].told);
        CHECK(limits.state == LIMITS_TOLD && limits.count == 1);
        expect_bar(usage_limit_of(&limits, LIMIT_WEEK), "Week", CASES[index].now, CASES[index].thousandths, CASES[index].detail);
    }
}

static void every_time_is_that_of_the_users_place(void) {
    const forebay_pair headers[] = {{WEEK_HEADER "utilization", "0.62"}, {WEEK_HEADER "reset", second_said(at(0, 20, 30))}};
    live_in("AAA-5:30");
    read_kept(headers, 2, at(0, 18, 0));
    expect_bar(usage_limit_of(&limits, LIMIT_WEEK), "Week", at(0, 18, 10), 620, "as of 23:30, new tomorrow at 02:00");
    expect_bar(usage_limit_of(&limits, LIMIT_WEEK), "Week", at(0, 20, 0), 620, "as of Sun 23:30, new at 02:00");
    live_in("BBB8");
    expect_bar(usage_limit_of(&limits, LIMIT_WEEK), "Week", at(0, 20, 0), 620, "as of 10:00, new at 12:30");
    live_in("UTC0");
}

static void a_number_without_an_end_goes_out_of_date_by_its_window(void) {
    const forebay_pair headers[] = {{WEEK_HEADER "utilization", "0.62"}, {FIVE_HOURS_HEADER "utilization", "0.3"}};
    read_kept(headers, 2, at(0, 14, 2));
    CHECK(limits.count == 2);
    expect_bar(usage_limit_of(&limits, LIMIT_WEEK), "Week", at(6, 14, 0), 620, "as of Sun 14:02, when it is new again was not told");
    expect_bar(usage_limit_of(&limits, LIMIT_WEEK), "Week", at(7, 14, 2), UNKNOWN_BAR, "the last number, of Dec 27, is out of date");
    expect_bar(usage_limit_of(&limits, "5h"), "5 hours", at(0, 19, 1), 300, "as of 14:02, when it is new again was not told");
    expect_bar(usage_limit_of(&limits, "5h"), "5 hours", at(0, 19, 2), UNKNOWN_BAR, "the last number, of today 14:02, is out of date");
}

static void a_form_nobody_expects_is_said_and_is_no_zero(void) {
    static const char *const USED[] = {"much", "62", "-0.1", "{\"share\": 0.62}", "\"0.62\"", "true"};
    for (size_t index = 0; index < sizeof USED / sizeof *USED; index++) {
        const forebay_pair headers[] = {{WEEK_HEADER "utilization", USED[index]}, {WEEK_HEADER "reset", second_said(at(4, 9, 0))}};
        read_kept(headers, 2, at(0, 14, 2));
        expect_bar(usage_limit_of(&limits, LIMIT_WEEK), "Week", at(0, 14, 10), UNKNOWN_BAR,
                   "told in a form cc does not know, as of 14:02");
    }
    static const char *const RENEWED[] = {"2026-12-31T09:00:00Z", "-5", "1798707600000", "[]"};
    for (size_t index = 0; index < sizeof RENEWED / sizeof *RENEWED; index++) {
        const forebay_pair headers[] = {{WEEK_HEADER "utilization", "0.62"}, {WEEK_HEADER "reset", RENEWED[index]}};
        read_kept(headers, 2, at(0, 14, 2));
        expect_bar(usage_limit_of(&limits, LIMIT_WEEK), "Week", at(0, 14, 10), 620,
                   "as of 14:02, when it is new again was told in a form cc does not know");
    }
}

static void each_window_that_came_is_told_by_its_name(void) {
    static const char *const NAMES[][2] = {{"5h", "5 hours"}, {"1h", "1 hour"}, {"7d", "Week"}, {"30d", "30 days"}, {"7d_pear", "7d_pear"}};
    for (size_t index = 0; index < sizeof NAMES / sizeof *NAMES; index++) {
        char name[96];
        snprintf(name, sizeof name, "Anthropic-RateLimit-Unified-%s-Utilization", NAMES[index][0]);
        read_kept(&(forebay_pair){name, "0.5"}, 1, at(0, 14, 2));
        CHECK(limits.count == 1);
        expect_bar(usage_limit_of(&limits, NAMES[index][0]), NAMES[index][1], at(0, 14, 10), 500,
                   "as of 14:02, when it is new again was not told");
    }
    const forebay_pair others[] = {{WEEK_HEADER "status", "allowed"}, {"anthropic-ratelimit-unified-overage-utilization", "0.5"},
                                   {"anthropic-ratelimit-unified-utilization", "0.5"}};
    read_kept(others, 3, at(0, 14, 2));
    CHECK(limits.state == LIMITS_UNKNOWN && limits.count == 0);
}

static void a_value_keeps_the_time_it_was_told_at(void) {
    const forebay_pair week = {WEEK_HEADER "utilization", "0.62"};
    const forebay_pair hours[] = {{FIVE_HOURS_HEADER "utilization", "0.3"}, {WEEK_HEADER "utilization", NULL}};
    read_kept(&week, 1, at(0, 14, 2));
    keep_limits(hours, 2, (double)at(0, 16, 30) * 1000);
    read_limits();
    CHECK(limits.count == 2);
    expect_bar(usage_limit_of(&limits, LIMIT_WEEK), "Week", at(0, 16, 40), 620, "as of 14:02, when it is new again was not told");
    expect_bar(usage_limit_of(&limits, "5h"), "5 hours", at(0, 16, 40), 300, "as of 16:30, when it is new again was not told");
}

static void the_week_of_one_model_has_no_name(void) {
    static const char *const TOLD = "{\"others\": {\"a1b2\": {\"utilization\": 0.91, \"resets_at\": 1798707600, \"at_limit\": false}, "
                                    "\"c3d4\": {\"utilization\": \"most\"}, \"e5f6\": {\"utilization\": 0.2, \"resets_at\": null}}}";
    static const char *const UNEXPECTED[] = {"0.91", "[]", "{\"others\": 3}", "many"};
    read_kept(&(forebay_pair){MODELS_HEADER, TOLD}, 1, at(0, 14, 2));
    CHECK(limits.count == 3);
    if (limits.count == 3) {
        expect_bar(&limits.list[0], "One model, a week", at(0, 14, 10), 910, "as of 14:02, new on Thu 09:00");
        expect_bar(&limits.list[1], "One model, a week", at(0, 14, 10), UNKNOWN_BAR, "told in a form cc does not know, as of 14:02");
        expect_bar(&limits.list[2], "One model, a week", at(0, 14, 10), 200, "as of 14:02, when it is new again was not told");
    }
    for (size_t index = 0; index < sizeof UNEXPECTED / sizeof *UNEXPECTED; index++) {
        read_kept(&(forebay_pair){MODELS_HEADER, UNEXPECTED[index]}, 1, at(0, 14, 2));
        CHECK(limits.count == 1);
        expect_bar(limits.list, "One model, a week", at(0, 14, 10), UNKNOWN_BAR, "told in a form cc does not know, as of 14:02");
    }
    read_kept(&(forebay_pair){MODELS_HEADER, "{\"others\": {}}"}, 1, at(0, 14, 2));
    CHECK(limits.state == LIMITS_UNKNOWN);
}

static void nothing_kept_and_nothing_readable_are_two_things(void) {
    remove_scene_file(SETTINGS_FOLDER, "limits.json");
    read_limits();
    CHECK(limits.state == LIMITS_UNKNOWN && limits.count == 0);
    write_scene_file(SETTINGS_FOLDER, "limits.json", "{ no json");
    read_limits();
    CHECK(limits.state == LIMITS_DAMAGED && limits.count == 0);
    write_scene_file(SETTINGS_FOLDER, "limits.json", "{\"format\": 7, \"headers\": {}}");
    read_limits();
    CHECK(limits.state == LIMITS_OF_ANOTHER_VERSION && limits.count == 0);
    write_scene_file(SETTINGS_FOLDER, "limits.json", "[]");
    read_limits();
    CHECK(limits.state == LIMITS_DAMAGED);
    remove_scene_file(SETTINGS_FOLDER, "limits.json");
    CHECK(spisor_make_directories(LIMITS_RECORD) == SPISOR_OK);
    read_limits();
    CHECK(limits.state == LIMITS_UNREADABLE);
    CHECK(REMOVE_FOLDER(LIMITS_RECORD) == 0);
}

static void a_number_of_a_time_to_come_is_not_known(void) {
    const forebay_pair headers[] = {{WEEK_HEADER "utilization", "0.62"}, {WEEK_HEADER "reset", second_said(at(4, 9, 0))}};
    read_kept(headers, 2, at(0, 14, 2));
    expect_bar(usage_limit_of(&limits, LIMIT_WEEK), "Week", at(0, 13, 52), 620, "as of 14:02, new on Thu 09:00");
    expect_bar(usage_limit_of(&limits, LIMIT_WEEK), "Week", at(0, 13, 51), UNKNOWN_BAR, "told at a time that is still to come, so not known");
}

static void a_window_of_no_known_length_is_out_of_date_after_a_day(void) {
    const forebay_pair lone = {"anthropic-ratelimit-unified-7d_pear-utilization", "0.5"};
    const forebay_pair ending[] = {lone, {"anthropic-ratelimit-unified-7d_pear-reset", second_said(at(4, 9, 0))}};
    read_kept(&lone, 1, at(0, 14, 2));
    expect_bar(limits.list, "7d_pear", at(1, 14, 1), 500, "as of Sun 14:02, when it is new again was not told");
    expect_bar(limits.list, "7d_pear", at(1, 14, 2), UNKNOWN_BAR, "the last number, of Sun 14:02, is out of date");
    read_kept(ending, 2, at(0, 14, 2));
    expect_bar(limits.list, "7d_pear", at(2, 14, 2), 500, "as of Sun 14:02, new on Thu 09:00");
}

/** Writes a record of count windows as a front door gone wrong would. */
static void write_windows(int count) {
    size_t size = (size_t)count * 128 + 128;
    char *text = spisor_memory_allocate(size);
    size_t length = (size_t)snprintf(text, size, "{\"format\": 1, \"door\": \"d\", \"login\": 1, \"headers\": {");
    for (int index = 0; index < count; index++) {
        length += (size_t)snprintf(text + length, size - length, "%s\"anthropic-ratelimit-unified-%dd-utilization\": {\"value\": \"0.5\", \"at\": %lld}",
                                   index == 0 ? "" : ", ", index + 1, (long long)at(0, 14, 2) * 1000);
    }
    snprintf(text + length, size - length, "}}");
    write_scene_file(SETTINGS_FOLDER, "limits.json", text);
    spisor_memory_release(text);
}

static void more_windows_than_anybody_has_are_not_all_read(void) {
    write_windows(MOST_LIMITS);
    read_limits();
    CHECK(limits.count == MOST_LIMITS && !limits.is_cut);
    write_windows(MOST_LIMITS + 1);
    read_limits();
    CHECK(limits.count == MOST_LIMITS && limits.is_cut);
    write_windows(20000);
    int64_t began = now_milliseconds();
    read_limits();
    int64_t took = now_milliseconds() - began;
    CHECK(limits.count == MOST_LIMITS && limits.is_cut && took < 30000);
    remove_scene_file(SETTINGS_FOLDER, "limits.json");
}

int main(void) {
    a_week_is_told_with_its_time_and_its_end();
    every_time_is_that_of_the_users_place();
    a_number_without_an_end_goes_out_of_date_by_its_window();
    a_form_nobody_expects_is_said_and_is_no_zero();
    each_window_that_came_is_told_by_its_name();
    a_value_keeps_the_time_it_was_told_at();
    the_week_of_one_model_has_no_name();
    nothing_kept_and_nothing_readable_are_two_things();
    a_number_of_a_time_to_come_is_not_known();
    a_window_of_no_known_length_is_out_of_date_after_a_day();
    more_windows_than_anybody_has_are_not_all_read();
    usage_limits_end(&limits);
    return check_summary("usage_limits_test");
}
