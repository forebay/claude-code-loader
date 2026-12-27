#include "usage_limits.h"

#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "spisor/allocation.h"
#include "spisor/definition.h"
#include "spisor/file.h"
#include "spisor/json_file.h"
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
#define MOST_AHEAD (10 * INT64_C(60000))
/** The version of a store of forebay's, which stands in every one of them. */
#define FORMAT_MEMBER "format"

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

/** Another limit of limits, told at told_at and nothing of it known. */
static usage_limit *add_limit(usage_limits *limits, double told_at) {
    limits->list[limits->count] = (usage_limit){.told_at = moment_of(told_at)};
    return &limits->list[limits->count++];
}

/** Whether there is room for another, which is_cut says there was not. */
static int has_room(usage_limits *limits) {
    limits->is_cut = limits->is_cut || limits->count == MOST_LIMITS;
    return !limits->is_cut;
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
    limit->window = window_in(header->name, length);
    if (limit->window == NULL) {
        return 0;
    }
    take_used(limit, header->form == FOREBAY_KEPT_NUMBER, header->number);
    find_renewal(limit, kept);
    return 1;
}

static void take_model(usage_limits *limits, const cJSON *told, double told_at) {
    const cJSON *used = member(told, "utilization");
    const cJSON *renewal = member(told, "resets_at");
    usage_limit *limit = add_limit(limits, told_at);
    take_used(limit, cJSON_IsNumber(used), used == NULL ? 0 : used->valuedouble);
    if (renewal != NULL && !cJSON_IsNull(renewal)) {
        take_renewal(limit, cJSON_IsNumber(renewal), renewal->valuedouble);
    }
}

/** @implNote forebay has read the text as JSON already, so what cannot be read here is a lack of memory. */
static int take_models(usage_limits *limits, const forebay_kept_header *header) {
    cJSON *told = header->form == FOREBAY_KEPT_JSON ? cJSON_Parse(header->text) : NULL;
    const cJSON *models = member(told, "others");
    int is_whole = told != NULL || header->form != FOREBAY_KEPT_JSON;
    const cJSON *model = cJSON_IsObject(models) ? models->child : NULL;
    if (is_whole && !cJSON_IsObject(models)) {
        take_model(limits, NULL, header->kept_at);
    }
    for (; model != NULL && has_room(limits); model = model->next) {
        take_model(limits, model, header->kept_at);
    }
    cJSON_Delete(told);
    return is_whole;
}

static int take_headers(usage_limits *limits, const forebay_kept_headers_answer *kept) {
    int is_whole = 1;
    for (size_t index = 0; is_whole && !limits->is_cut && index < kept->header_count; index++) {
        const forebay_kept_header *header = &kept->headers[index];
        size_t length = window_length_in(header->name, USED_SUFFIX);
        int is_of_models = is_named(header->name, MODELS_HEADER);
        if ((length == 0 && !is_of_models) || !has_room(limits)) {
            continue;
        }
        is_whole = is_of_models ? take_models(limits, header) : take_window(limits, kept, header, length);
    }
    return is_whole;
}

/** Why forebay reads nothing in record_file; 0 when memory runs out. */
static int find_fault(const char *record_file, limits_state *state) {
    size_t length = 0;
    spisor_read_outcome outcome = SPISOR_READ_FAILED;
    spisor_json_file_state form = SPISOR_JSON_FILE_UNREADABLE;
    uint8_t *text = spisor_read_file_reporting(record_file, &length, &outcome);
    cJSON *record = text == NULL ? NULL : spisor_parse_json_text(text, length, &form);
    *state = text == NULL                                  ? LIMITS_UNREADABLE
             : cJSON_IsNumber(member(record, FORMAT_MEMBER)) ? LIMITS_OF_ANOTHER_VERSION
                                                             : LIMITS_DAMAGED;
    cJSON_Delete(record);
    spisor_memory_release(text);
    return outcome != SPISOR_READ_OUT_OF_MEMORY && form != SPISOR_JSON_FILE_OUT_OF_MEMORY;
}

static int take_kept(usage_limits *limits, const forebay_kept_headers_answer *kept) {
    limits->list = spisor_memory_allocate_zeroed(MOST_LIMITS, sizeof *limits->list);
    if (limits->list == NULL || !take_headers(limits, kept)) {
        return 0;
    }
    limits->state = limits->count > 0 ? LIMITS_TOLD : LIMITS_UNKNOWN;
    return 1;
}

int usage_limits_read(const forebay_routing_definition *flow, const char *record_file, usage_limits *limits) {
    forebay_kept_headers_argument argument = SPISOR_INIT(forebay_kept_headers_argument);
    forebay_kept_headers_answer kept = SPISOR_INIT(forebay_kept_headers_answer);
    argument.record_file = record_file;
    *limits = (usage_limits){.state = LIMITS_UNREADABLE};
    spisor_status status = flow->kept_headers(flow->context, &argument, &kept, NULL);
    int is_whole = status != SPISOR_OUT_OF_MEMORY;
    if (status == SPISOR_OK) {
        is_whole = kept.state == FOREBAY_KEPT_RECORD_UNREADABLE ? find_fault(record_file, &limits->state)
                                                                : take_kept(limits, &kept);
    }
    flow->release_kept_headers_answer(flow->context, &kept);
    return is_whole;
}

void usage_limits_end(usage_limits *limits) {
    for (size_t index = 0; index < limits->count; index++) {
        spisor_memory_release(limits->list[index].window);
    }
    spisor_memory_release(limits->list);
    *limits = (usage_limits){.state = LIMITS_UNREADABLE};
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

int is_usage_limit_ahead(const usage_limit *limit, int64_t now) {
    return limit->told_at - now > MOST_AHEAD;
}

int is_usage_limit_over(const usage_limit *limit, int64_t now) {
    int64_t whole = window_milliseconds(limit->window);
    int is_end_ahead = limit->renewal_telling == LIMIT_TOLD && limit->renewed_at > now;
    int64_t lasts = whole > 0 ? whole : DAY;
    return was_usage_limit_renewed(limit, now) || ((whole > 0 || !is_end_ahead) && now - limit->told_at >= lasts);
}
