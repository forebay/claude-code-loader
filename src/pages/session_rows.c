#include "pages/session_rows.h"

#include <string.h>

#include "text.h"
#include "visible_text.h"

#define OPEN_ROW "open/"
#define SHORT_ID_LENGTH 6

const cJSON *open_sessions(const claude_pages *pages) {
    return pages->questions.known[QUESTION_SESSIONS].state == CLAUDE_FAILED ? NULL : page_answer(&pages->questions, QUESTION_SESSIONS);
}

const char *open_session_row(page_texts *texts, const cJSON *session) {
    return is_first_called(session, "id") ? page_text_joined(texts, OPEN_ROW, json_text(session, "id"), NULL) : NULL;
}

int is_open_session_row(const char *row) {
    return strncmp(row, OPEN_ROW, strlen(OPEN_ROW)) == 0;
}

const cJSON *open_session_of(const claude_pages *pages, const char *row) {
    return is_open_session_row(row) ? item_called(open_sessions(pages), "id", row + strlen(OPEN_ROW)) : NULL;
}

/** @implNote One of Claude Code has a `name`, one of our record a `title`. */
const char *session_name(page_texts *texts, const cJSON *session) {
    char begin[SHORT_ID_LENGTH + 1] = "";
    const char *name = json_text(session, "name");
    const char *title = name == NULL ? json_text(session, "title") : name;
    const char *id = json_text(session, "id");
    if (filled_text(title) != NULL) {
        return page_text_taken(texts, visible_text(title));
    }
    strncat(begin, id == NULL ? "" : id, SHORT_ID_LENGTH);
    return page_text_joined(texts, "no title", id == NULL ? "" : ", ", page_text_taken(texts, visible_text(begin)), NULL);
}

const char *session_folder(const claude_pages *pages, page_texts *texts, const cJSON *session) {
    const char *folder = json_text(session, "folder");
    const char *shortened = folder == NULL ? NULL
                                           : page_text_taken(texts, shortened_path(pages->place->session->environment, folder));
    return folder == NULL ? "a folder not told" : page_text_taken(texts, visible_text(shortened));
}

const char *session_waits_for(page_texts *texts, const cJSON *session) {
    const char *state = json_text(session, "state");
    const char *what = json_text(session, "waitsFor");
    if (state == NULL || strcmp(state, "waiting") != 0) {
        return NULL;
    }
    return what == NULL ? "you" : page_text_taken(texts, visible_text(what));
}
