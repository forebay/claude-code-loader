#include "pages/texts.h"

#include <ctype.h>
#include <stdarg.h>

#include "nothing_started.h"
#include "spisor/allocation.h"
#include "text.h"

#define MOST_PARTS 12

const char *page_text_taken(page_texts *texts, char *text) {
    if (texts->kept == NULL) {
        texts->kept = cJSON_CreateArray();
    }
    cJSON *kept = text == NULL ? NULL : cJSON_CreateString(text);
    int is_kept = kept != NULL && cJSON_AddItemToArray(texts->kept, kept);
    spisor_memory_release(text);
    if (!is_kept) {
        cJSON_Delete(kept);
        texts->has_failed = 1;
        return "";
    }
    return kept->valuestring;
}

const char *page_text_if_any(page_texts *texts, char *text, int is_out_of_memory) {
    if (text == NULL && !is_out_of_memory) {
        return NULL;
    }
    return page_text_taken(texts, text);
}

const char *page_text_joined(page_texts *texts, ...) {
    const char *parts[MOST_PARTS];
    size_t count = 0;
    va_list given;
    va_start(given, texts);
    for (const char *part = va_arg(given, const char *); part != NULL && count < MOST_PARTS; part = va_arg(given, const char *)) {
        parts[count++] = part;
    }
    va_end(given);
    return page_text_taken(texts, joined_text(parts, count));
}

static const char *begun(page_texts *texts, const char *text, int (*letter)(int)) {
    char *copy = spisor_memory_duplicate_text(text);
    if (copy != NULL) {
        copy[0] = (char)letter((unsigned char)copy[0]);
    }
    return page_text_taken(texts, copy);
}

const char *page_text_begun_large(page_texts *texts, const char *text) {
    return begun(texts, text, toupper);
}

const char *page_text_begun_small(page_texts *texts, const char *text) {
    return begun(texts, text, tolower);
}

const char *page_text_of_refusal(page_texts *texts, const cJSON *refusal) {
    const char *message = json_text(refusal, "message");
    const char *fix = json_text(refusal, "fix");
    if (message == NULL || fix == NULL) {
        return "Memory ran out. Close something else, then try again.";
    }
    return page_text_joined(texts, page_text_begun_large(texts, page_text_taken(texts, unstarted_text(message))), ". ",
                            page_text_begun_large(texts, fix), ".", NULL);
}

void page_texts_end(page_texts *texts) {
    cJSON_Delete(texts->kept);
    *texts = (page_texts){NULL, 0};
}
