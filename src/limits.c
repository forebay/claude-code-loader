#include "limits.h"

#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "spisor/allocation.h"
#include "spisor/definition.h"
#include "text.h"

#define HEADER_PREFIX "anthropic-ratelimit-unified-"
#define USED_SUFFIX "-utilization"
#define RENEWAL_SUFFIX "-reset"
#define MODELS_HEADER HEADER_PREFIX "usage-scopes"

#define HOUR INT64_C(3600000)
#define DAY (24 * HOUR)
/** Above all of it only what goes beyond the plan is told, so from here on the number is no share. */
#define MOST_USED 10
/** The end of the year 2999, in seconds, up to which every system tells a time of day. */
#define LAST_SECOND 32503680000.0
#define MOST_UNITS 1000

/* The names. */

static char small_letter(char letter) {
    return letter >= 'A' && letter <= 'Z' ? (char)(letter - 'A' + 'a') : letter;
}

static int is_spelled(const char *text, const char *small, size_t length) {
    for (size_t index = 0; index < length; index++) {
        if (small_letter(text[index]) != small[index]) {
            return 0;
        }
    }
    return 1;
}

static int is_named(const char *name, const char *small) {
    return strlen(name) == strlen(small) && is_spelled(name, small, strlen(small));
}

/** The length of the window that stands in name, behind HEADER_PREFIX and before suffix; 0 for a header of another kind. */
static size_t window_length_in(const char *name, const char *suffix) {
    size_t around = strlen(HEADER_PREFIX) + strlen(suffix);
    size_t length = strlen(name);
    int is_of_window = length > around && is_spelled(name, HEADER_PREFIX, strlen(HEADER_PREFIX)) &&
                       is_spelled(name + length - strlen(suffix), suffix, strlen(suffix));
    const char first = is_of_window ? name[strlen(HEADER_PREFIX)] : '\0';
    return first >= '0' && first <= '9' ? length - around : 0;
}

static char *window_in(const char *name, size_t length) {
    char *window = spisor_memory_allocate(length + 1);
    for (size_t index = 0; window != NULL && index < length; index++) {
        window[index] = small_letter(name[strlen(HEADER_PREFIX) + index]);
    }
    if (window != NULL) {
        window[length] = '\0';
    }
    return window;
}

int usage_window_units(const char *window, char *unit) {
    char *end = NULL;
    long count = window[0] >= '0' && window[0] <= '9' ? strtol(window, &end, 10) : 0;
    if (count <= 0 || count >= MOST_UNITS || (*end != 'd' && *end != 'h') || end[1] != '\0') {
        return 0;
    }
    *unit = *end;
    return (int)count;
}

static int64_t window_milliseconds(const char *window) {
    char unit = '\0';
    int64_t count = usage_window_units(window == NULL ? LIMIT_WEEK : window, &unit);
    return count * (unit == 'd' ? DAY : HOUR);
}

/* The values. */

static int64_t moment_of(double milliseconds) {
    return milliseconds > 0 && milliseconds < LAST_SECOND * 1000 ? (int64_t)milliseconds : 0;
}

static void take_used(usage_limit *limit, int is_number, double number) {
    int is_share = is_number && number >= 0 && number <= MOST_USED;
    limit->used_telling = is_share ? LIMIT_TOLD : LIMIT_NOT_UNDERSTOOD;
    limit->used = is_share ? number : 0;
}

static void take_renewal(usage_limit *limit, int is_number, double number) {
    int is_moment = is_number && number > 0 && number < LAST_SECOND;
    limit->renewal_telling = is_moment ? LIMIT_TOLD : LIMIT_NOT_UNDERSTOOD;
    limit->renewed_at = is_moment ? moment_of(number * 1000) : 0;
}

/** Another limit of limits, told at told_at and nothing of it known; NULL when memory runs out. */
static usage_limit *add_limit(usage_limits *limits, double told_at) {
    usage_limit *list = spisor_memory_reallocate(limits->list, (limits->count + 1) * sizeof *list);
    if (list == NULL) {
        return NULL;
    }
    limits->list = list;
    list[limits->count] = (usage_limit){.told_at = moment_of(told_at)};
    return &list[limits->count++];
}

static void find_renewal(usage_limit *limit, const forebay_kept_headers_answer *kept) {
    for (size_t index = 0; index < kept->header_count; index++) {
        const forebay_kept_header *header = &kept->headers[index];
        size_t length = window_length_in(header->name, RENEWAL_SUFFIX);
        if (length == strlen(limit->window) && is_spelled(header->name + strlen(HEADER_PREFIX), limit->window, length)) {
            take_renewal(limit, header->form == FOREBAY_KEPT_NUMBER, header->number);
        }
    }
}

static int take_window(usage_limits *limits, const forebay_kept_headers_answer *kept, const forebay_kept_header *header,
                       size_t length) {
    usage_limit *limit = add_limit(limits, header->kept_at);
    if (limit == NULL) {
        return 0;
    }
    limit->window = window_in(header->name, length);
    if (limit->window == NULL) {
        return 0;
    }
    take_used(limit, header->form == FOREBAY_KEPT_NUMBER, header->number);
    find_renewal(limit, kept);
    return 1;
}

static int take_model(usage_limits *limits, const cJSON *told, double told_at) {
    const cJSON *used = member(told, "utilization");
    const cJSON *renewal = member(told, "resets_at");
    usage_limit *limit = add_limit(limits, told_at);
    if (limit == NULL) {
        return 0;
    }
    take_used(limit, cJSON_IsNumber(used), used == NULL ? 0 : used->valuedouble);
    if (renewal != NULL && !cJSON_IsNull(renewal)) {
        take_renewal(limit, cJSON_IsNumber(renewal), renewal->valuedouble);
    }
    return 1;
}

/** @implNote forebay has read the text as JSON already, so what cannot be read here is a lack of memory. */
static int take_models(usage_limits *limits, const forebay_kept_header *header) {
    cJSON *told = header->form == FOREBAY_KEPT_JSON ? cJSON_Parse(header->text) : NULL;
    const cJSON *models = member(told, "others");
    int is_whole = told != NULL || header->form != FOREBAY_KEPT_JSON;
    const cJSON *model;
    if (is_whole && !cJSON_IsObject(models)) {
        is_whole = take_model(limits, NULL, header->kept_at);
    }
    cJSON_ArrayForEach(model, models) {
        is_whole = is_whole && take_model(limits, model, header->kept_at);
    }
    cJSON_Delete(told);
    return is_whole;
}

static int take_headers(usage_limits *limits, const forebay_kept_headers_answer *kept) {
    int is_whole = 1;
    for (size_t index = 0; is_whole && index < kept->header_count; index++) {
        const forebay_kept_header *header = &kept->headers[index];
        size_t length = window_length_in(header->name, USED_SUFFIX);
        if (length > 0) {
            is_whole = take_window(limits, kept, header, length);
        } else if (is_named(header->name, MODELS_HEADER)) {
            is_whole = take_models(limits, header);
        }
    }
    return is_whole;
}

int usage_limits_read(const forebay_routing_definition *flow, const char *record_file, usage_limits *limits) {
    forebay_kept_headers_argument argument = SPISOR_INIT(forebay_kept_headers_argument);
    forebay_kept_headers_answer kept = SPISOR_INIT(forebay_kept_headers_answer);
    argument.record_file = record_file;
    *limits = (usage_limits){LIMITS_UNREADABLE, NULL, 0};
    spisor_status status = flow->kept_headers(flow->context, &argument, &kept, NULL);
    int is_whole = status != SPISOR_OUT_OF_MEMORY;
    if (status == SPISOR_OK && kept.state != FOREBAY_KEPT_RECORD_UNREADABLE) {
        is_whole = take_headers(limits, &kept);
        limits->state = limits->count > 0 ? LIMITS_TOLD : LIMITS_UNKNOWN;
    }
    flow->release_kept_headers_answer(flow->context, &kept);
    return is_whole;
}

void usage_limits_end(usage_limits *limits) {
    for (size_t index = 0; index < limits->count; index++) {
        spisor_memory_release(limits->list[index].window);
    }
    spisor_memory_release(limits->list);
    *limits = (usage_limits){LIMITS_UNREADABLE, NULL, 0};
}

/* What they say. */

const usage_limit *usage_limit_of(const usage_limits *limits, const char *name) {
    for (size_t index = 0; index < limits->count; index++) {
        const char *window = limits->list[index].window;
        if (window != NULL && strcmp(window, name) == 0) {
            return &limits->list[index];
        }
    }
    return NULL;
}

int was_usage_limit_renewed(const usage_limit *limit, int64_t now) {
    return limit->renewal_telling == LIMIT_TOLD && limit->renewed_at <= now && limit->told_at < limit->renewed_at;
}

int is_usage_limit_over(const usage_limit *limit, int64_t now) {
    int64_t whole = window_milliseconds(limit->window);
    return was_usage_limit_renewed(limit, now) || (whole > 0 && now - limit->told_at >= whole);
}
