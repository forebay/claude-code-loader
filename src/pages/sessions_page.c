#include "pages/own.h"

#include <string.h>

#include "cli/refusal.h"
#include "now.h"
#include "pages/ago.h"
#include "pages/claude_state.h"
#include "pages/paint.h"
#include "pages/programs.h"
#include "pages/session_rows.h"
#include "said.h"
#include "sessions.h"
#include "spisor/file.h"
#include "text.h"
#include "visible_text.h"
#include "woken_session.h"

#define NEW_ROW "new"
#define AGAIN_ROW "again"
#define EARLIER_ROW "earlier/"
#define NEW_KEY "n"
#define FOLDER_KEY "f"
#define AGAIN_KEY "r"

/* What is shown. */

static int is_of_this_folder(const claude_pages *pages, const cJSON *session) {
    const char *folder = json_text(session, "folder");
    const char *here = pages->place->session->folder;
    return folder != NULL && here != NULL && is_same_folder(folder, here);
}

static int is_shown(const claude_pages *pages, const cJSON *session) {
    return !pages->is_this_folder_only || is_of_this_folder(pages, session);
}

/** When session, one that is open, was started: `, started today 13:40`. */
static const char *started_said(page_texts *texts, const cJSON *session) {
    char time[MOMENT_SIZE] = "";
    const cJSON *started_at = member(session, "startedAt");
    if (cJSON_IsNumber(started_at)) {
        moment_said(time, (int64_t)started_at->valuedouble, now_milliseconds());
    }
    return time[0] == '\0' ? "" : page_text_joined(texts, ", started ", time, NULL);
}

static terminal_cell standing_of(page_texts *texts, const cJSON *session) {
    const char *waits_for = session_waits_for(texts, session);
    const char *state = json_text(session, "state");
    if (waits_for != NULL) {
        return (terminal_cell){page_text_joined(texts, "waits for ", waits_for, NULL), TERMINAL_ROLE_WARNING_TEXT};
    }
    uint32_t role = state != NULL && strcmp(state, "failed") == 0 ? TERMINAL_ROLE_DANGER_TEXT : TERMINAL_ROLE_TEXT;
    return (terminal_cell){page_text_joined(texts, state == NULL ? "not known" : state, started_said(texts, session), NULL), role};
}

static const char *about_elsewhere(const claude_pages *pages, page_texts *texts, const cJSON *session) {
    const char *waits_for = session_waits_for(texts, session);
    const char *folder = session_folder(pages, texts, session);
    return waits_for == NULL
               ? page_text_joined(texts, "It is open in another terminal, in ", folder, ". It cannot be brought here.", NULL)
               : page_text_joined(texts, "It waits for ", waits_for, " in another terminal, in ", folder,
                                  ". Go there to answer it: it cannot be brought here.", NULL);
}

/** @implNote One whose window was closed cannot go on, which Claude Code itself does not say. */
static const char *about_background(const claude_pages *pages, const cJSON *words) {
    const char *arguments[2] = {cJSON_GetStringValue(cJSON_GetArrayItem(words, 0)), cJSON_GetStringValue(cJSON_GetArrayItem(words, 1))};
    const char *told = told_of_woken_session(pages->place->session->environment, pages->place->session_files, arguments, 2);
    return told != NULL ? told : "It comes into this terminal. You are back here once you leave it.";
}

static void tell_open(const claude_pages *pages, page_texts *texts, const cJSON *session) {
    const cJSON *words = items_of(member(session, "open"));
    paint_row(pages->writer, &(page_row){.id = open_session_row(texts, session),
                                         .label = session_name(texts, session),
                                         .cells = {{session_folder(pages, texts, session), TERMINAL_ROLE_TEXT_MUTED},
                                                   standing_of(texts, session)},
                                         .about = words == NULL ? about_elsewhere(pages, texts, session)
                                                                : about_background(pages, words),
                                         .keys = {{PAGE_ENTER, words == NULL ? "where it is" : "bring it here"}}});
}

/** Tells those of the open sessions that are in the background, or those that are not, below heading; nothing for none. */
static int tell_open_group(const claude_pages *pages, page_texts *texts, const char *heading, int is_background) {
    static const page_column COLUMNS[] = {{"Session", 0}, {"Folder", 1}, {"How it stands", 0}};
    int count = 0;
    const cJSON *session;
    cJSON_ArrayForEach(session, open_sessions(pages)) {
        if (cJSON_IsTrue(member(session, "isBackground")) != is_background || !is_shown(pages, session)) {
            continue;
        }
        if (count++ == 0) {
            pages->writer->heading(pages->writer->context, heading);
            paint_columns(pages->writer, COLUMNS, 3);
        }
        tell_open(pages, texts, session);
    }
    return count;
}

/** Says in place of the open sessions why they are not known. */
static int tell_unknown(const claude_pages *pages, page_texts *texts) {
    const claude_answer *known = &pages->questions.known[QUESTION_SESSIONS];
    if (open_sessions(pages) != NULL) {
        return 0;
    }
    pages->writer->heading(pages->writer->context, "Open now");
    paint_plain_columns(pages->writer);
    if (known->state != CLAUDE_FAILED) {
        paint_row(pages->writer, &(page_row){.label = claude_absence_said(pages, QUESTION_SESSIONS)});
        return 1;
    }
    paint_row(pages->writer, &(page_row){.id = AGAIN_ROW,
                                         .label = claude_absence_said(pages, QUESTION_SESSIONS),
                                         .about = page_text_of_refusal(texts, known->refusal),
                                         .keys = {{PAGE_ENTER, "ask again"}}});
    return 1;
}

static const char *model_said(page_texts *texts, const cJSON *session) {
    const char *model = json_text(session, "model");
    return model == NULL ? "" : page_text_taken(texts, visible_text(model));
}

static void tell_earlier_one(const claude_pages *pages, page_texts *texts, const cJSON *session) {
    char started[MOMENT_SIZE] = "";
    const cJSON *seen_at = member(session, "seenAt");
    if (cJSON_IsNumber(seen_at)) {
        moment_said(started, (int64_t)seen_at->valuedouble, now_milliseconds());
    }
    const char *place = page_text_joined(texts, "It goes on in ", session_folder(pages, texts, session), ".", NULL);
    const char *doubt = " It may still be open: take it up only when you know that it is closed.";
    int is_known = pages->questions.known[QUESTION_SESSIONS].state == CLAUDE_ANSWERED;
    paint_row(pages->writer, &(page_row){.id = is_first_called(session, "id")
                                                   ? page_text_joined(texts, EARLIER_ROW, json_text(session, "id"), NULL)
                                                   : NULL,
                                         .label = session_name(texts, session),
                                         .cells = {{session_folder(pages, texts, session), TERMINAL_ROLE_TEXT_MUTED},
                                                   {page_text_joined(texts, started, NULL), TERMINAL_ROLE_TEXT},
                                                   {model_said(texts, session), TERMINAL_ROLE_TEXT_MUTED}},
                                         .about = page_text_joined(texts, place, is_known ? "" : doubt, NULL),
                                         .keys = {{PAGE_ENTER, "take it up"}}});
}

/** The sessions of our record that are not open as far as is known; NULL when memory runs out. */
static cJSON *earlier_ones(const claude_pages *pages) {
    return earlier_sessions(pages->facts.seen, page_answer(&pages->questions, QUESTION_SESSIONS));
}

static int tell_earlier(const claude_pages *pages, page_texts *texts, const cJSON *earlier) {
    static const page_column COLUMNS[] = {{"Session", 0}, {"Folder", 1}, {"Started", 0}, {"Model", 2}};
    int count = 0;
    const cJSON *session;
    cJSON_ArrayForEach(session, earlier) {
        if (!is_shown(pages, session)) {
            continue;
        }
        if (count++ == 0) {
            pages->writer->heading(pages->writer->context, "Earlier");
            paint_columns(pages->writer, COLUMNS, 4);
        }
        tell_earlier_one(pages, texts, session);
    }
    return count;
}

static void tell_nothing(const claude_pages *pages, page_texts *texts) {
    const char *open = pages->is_this_folder_only ? "No session of this folder is open" : "No session is open";
    const char *earlier = pages->facts.seen_refusal != NULL ? "." : ", and none was started since cc is installed.";
    pages->writer->text(pages->writer->context, page_text_joined(texts, open, earlier, NULL), TERMINAL_ROLE_TEXT_MUTED);
    paint_plain_columns(pages->writer);
    paint_row(pages->writer, &(page_row){.id = NEW_ROW, .label = "Start a new one", .keys = {{PAGE_ENTER, "start"}}});
}

static void tell_keys(const claude_pages *pages, int has_rows) {
    const terminal_writer *writer = pages->writer;
    writer->key(writer->context, NEW_KEY, "new");
    writer->key(writer->context, FOLDER_KEY, pages->is_this_folder_only ? "every folder" : "only this folder");
    writer->key(writer->context, AGAIN_KEY, "ask again");
    if (has_rows) {
        writer->search(writer->context, "sessions");
    }
}

static void tell(claude_pages *pages, page_texts *texts) {
    cJSON *earlier = earlier_ones(pages);
    texts->has_failed |= earlier == NULL;
    pages->writer->title(pages->writer->context, "Sessions", claude_asked_said(pages, texts, QUESTION_SESSIONS));
    if (pages->facts.seen_refusal != NULL) {
        pages->writer->text(pages->writer->context, page_text_of_refusal(texts, pages->facts.seen_refusal), TERMINAL_ROLE_WARNING_TEXT);
    }
    int count = tell_unknown(pages, texts);
    count += tell_open_group(pages, texts, "Open now", 0);
    count += tell_open_group(pages, texts, "In the background", 1);
    count += tell_earlier(pages, texts, earlier);
    if (count == 0) {
        tell_nothing(pages, texts);
    }
    tell_keys(pages, count > 0);
    cJSON_Delete(earlier);
}

/* The keys. */

static void look_again(claude_pages *pages) {
    pages_read_again(pages);
    page_questions_ask_again(&pages->questions, ASKS(QUESTION_SESSIONS));
}

static void start_new(claude_pages *pages, page_texts *texts) {
    cJSON *words = cJSON_CreateArray();
    if (pages->facts.start_refusal != NULL || words == NULL) {
        pages_set_refusal(pages, texts, SESSIONS_PAGE, pages->facts.start_refusal);
    } else {
        pages->place->start(pages->place->context, words, NULL);
    }
    cJSON_Delete(words);
}

static void bring_here(claude_pages *pages, page_texts *texts, const cJSON *words) {
    int exit_code = 0;
    if (!pages_run_claude(pages, texts, SESSIONS_PAGE, words, &exit_code)) {
        return;
    }
    if (exit_code != 0) {
        pages_await_key(pages);
    }
    look_again(pages);
}

static void go_to_open(claude_pages *pages, page_texts *texts, const cJSON *session) {
    const cJSON *words = items_of(member(session, "open"));
    if (words != NULL) {
        bring_here(pages, texts, words);
    } else {
        pages_set_news(pages, SESSIONS_PAGE, about_elsewhere(pages, texts, session), TERMINAL_ROLE_WARNING_TEXT);
    }
}

static void take_up(claude_pages *pages, page_texts *texts, const cJSON *session) {
    const char *folder = json_text(session, "folder");
    if (pages->facts.binary == NULL) {
        pages_set_refusal(pages, texts, SESSIONS_PAGE, pages->facts.start_refusal);
    } else if (folder != NULL && spisor_probe_file(folder) == SPISOR_FILE_MISSING) {
        const char *gone = page_text_joined(texts, "Its folder is gone, so it was not taken up: ", session_folder(pages, texts, session), NULL);
        pages_set_news(pages, SESSIONS_PAGE, gone, TERMINAL_ROLE_WARNING_TEXT);
    } else {
        pages->place->start(pages->place->context, member(session, "open"), folder);
    }
}

/** Does what Enter on the row of an earlier session means; 0 when memory runs out. */
static int take_up_row(claude_pages *pages, page_texts *texts, const char *row) {
    cJSON *ones = earlier_ones(pages);
    const cJSON *session = item_called(ones, "id", row + strlen(EARLIER_ROW));
    int is_known = ones != NULL;
    if (session != NULL) {
        take_up(pages, texts, session);
    }
    cJSON_Delete(ones);
    return is_known;
}

static int open_row(claude_pages *pages, page_texts *texts, const char *row) {
    const cJSON *session = open_session_of(pages, row);
    if (session != NULL) {
        go_to_open(pages, texts, session);
    }
    return strncmp(row, EARLIER_ROW, strlen(EARLIER_ROW)) == 0 ? take_up_row(pages, texts, row) : 1;
}

static int chosen(claude_pages *pages, page_texts *texts, const char *row, const char *key) {
    int is_enter = strcmp(key, PAGE_ENTER) == 0;
    if (strcmp(key, NEW_KEY) == 0 || (is_enter && strcmp(row, NEW_ROW) == 0)) {
        start_new(pages, texts);
    } else if (strcmp(key, AGAIN_KEY) == 0 || (is_enter && strcmp(row, AGAIN_ROW) == 0)) {
        look_again(pages);
    } else if (strcmp(key, FOLDER_KEY) == 0) {
        pages->is_this_folder_only = !pages->is_this_folder_only;
    } else if (is_enter) {
        return open_row(pages, texts, row);
    }
    return 1;
}

const own_page OWN_SESSIONS_PAGE = {SESSIONS_PAGE, ASKS(QUESTION_VERSION) | ASKS(QUESTION_SESSIONS), tell, chosen};
