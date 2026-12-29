#include "pages/claude_state.h"

#include <string.h>

#include "claude.h"
#include "pages/ago.h"
#include "pages/login_words.h"
#include "pages/programs.h"
#include "text.h"

#define LOGIN_SAID "Claude login: "

static const char *signed_in_said(const claude_pages *pages, page_texts *texts) {
    char day[DAY_SIZE];
    const char *ends_at = json_text(page_answer(&pages->questions, QUESTION_LOGIN), "endsAt");
    return login_sentence(pages, texts, ends_at != NULL && day_said(day, ends_at) ? day : NULL);
}

/** @implNote While Claude Code cannot be asked, what the files know of a login is told, as they do where it is asked by nobody. */
const char *claude_login_said(const claude_pages *pages, page_texts *texts) {
    const spisor_program_answer *known = &pages->questions.known[QUESTION_LOGIN];
    int is_version_asked = pages->questions.known[QUESTION_VERSION].state == SPISOR_PROGRAM_ASKING;
    switch (known->state) {
    case SPISOR_PROGRAM_ANSWERED:
        return signed_in_said(pages, texts);
    case SPISOR_PROGRAM_ASKING_FAILED:
        return LOGIN_SAID PAGE_NO_ANSWER;
    case SPISOR_PROGRAM_ASKING:
        return known->earlier == NULL ? LOGIN_SAID PAGE_ASKING
                                      : page_text_joined(texts, signed_in_said(pages, texts), ", asked again", NULL);
    default:
        return is_version_asked                  ? LOGIN_SAID PAGE_ASKING
               : is_login_unknown(&pages->facts) ? LOGIN_SAID "cannot be read"
                                                 : signed_in_said(pages, texts);
    }
}

const char *claude_version_said(const claude_pages *pages, page_texts *texts) {
    const spisor_program_answer *known = &pages->questions.known[QUESTION_VERSION];
    const char *version = json_text(known->value, "version");
    if (pages->facts.search_refusal != NULL) {
        return CLAUDE_LABEL ": not known";
    }
    if (pages->facts.binary == NULL) {
        return CLAUDE_LABEL " is not there";
    }
    if (version != NULL) {
        return page_text_joined(texts, CLAUDE_LABEL " ", version, NULL);
    }
    return known->state == SPISOR_PROGRAM_ASKING_FAILED ? CLAUDE_LABEL ": no answer" : CLAUDE_LABEL ": " PAGE_ASKING;
}

const char *claude_absence_said(const claude_pages *pages, page_question question) {
    spisor_program_answer_state version = pages->questions.known[QUESTION_VERSION].state;
    switch (pages->questions.known[question].state) {
    case SPISOR_PROGRAM_ASKING_FAILED:
        return PAGE_NO_ANSWER;
    case SPISOR_PROGRAM_ASKING:
        return PAGE_ASKING;
    default:
        return version == SPISOR_PROGRAM_ASKING          ? PAGE_ASKING
               : version == SPISOR_PROGRAM_ASKING_FAILED ? PAGE_NO_ANSWER
                                                         : "not known";
    }
}

const char *claude_asked_said(const claude_pages *pages, page_texts *texts, page_question question) {
    char time[MOMENT_SIZE];
    const spisor_program_answer *known = &pages->questions.known[question];
    if (known->state == SPISOR_PROGRAM_ASKING_FAILED || page_answer(&pages->questions, question) == NULL) {
        const char *absence = claude_absence_said(pages, question);
        return strcmp(absence, PAGE_ASKING) == 0 ? absence : "";
    }
    time_said(time, known->value != NULL ? known->answered_at : known->earlier_at);
    return page_text_joined(texts, known->value == NULL ? "asking, this is of " : "asked ", time, NULL);
}

const char *claude_silence_said(const claude_pages *pages, page_texts *texts) {
    const spisor_program_answer *known = pages->questions.known;
    int has_no_version = known[QUESTION_VERSION].state == SPISOR_PROGRAM_ASKING_FAILED;
    const spisor_program_answer *failed = &known[has_no_version ? QUESTION_VERSION : QUESTION_LOGIN];
    return failed->state == SPISOR_PROGRAM_ASKING_FAILED ? page_text_of_refusal(texts, failed->refusal) : NULL;
}

/** The words that sign in, NULL where they are not known. */
static const cJSON *words_to_sign_in(const claude_pages *pages) {
    return member(page_answer(&pages->questions, QUESTION_LOGIN), "signIn");
}

int is_claude_signed_out(const claude_pages *pages) {
    int is_answered = page_answer(&pages->questions, QUESTION_LOGIN) != NULL;
    int may_be_asked = pages->facts.binary != NULL && !is_application_offered(pages);
    return page_login(&pages->facts).kind == LOGIN_NONE && (is_answered || (may_be_asked && !is_login_unknown(&pages->facts)));
}

int can_sign_in_to_claude(const claude_pages *pages) {
    return words_to_sign_in(pages) != NULL;
}

/** @implNote Whether somebody is signed in afterwards is what Claude Code says then, not how its command ended. */
int sign_in_to_claude(claude_pages *pages, page_texts *texts) {
    int exit_code = 0;
    const cJSON *words = words_to_sign_in(pages);
    if (words == NULL) {
        pages_set_news(pages, HOME_PAGE, "How to sign in is known once " CLAUDE_LABEL " has answered. " PAGE_AGAIN_SAID,
                       TERMINAL_ROLE_WARNING_TEXT);
        return 0;
    }
    if (!pages_run_claude(pages, texts, HOME_PAGE, words, &exit_code)) {
        return 0;
    }
    if (exit_code != 0) {
        pages_await_key(pages);
        pages_set_news(pages, HOME_PAGE, "The sign-in ended before it was done.", TERMINAL_ROLE_WARNING_TEXT);
    }
    return 1;
}
