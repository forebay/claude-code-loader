#include "pages/login_words.h"

#include <string.h>

#include "claude.h"
#include "pages/settings_rows.h"
#include "text.h"

model_login login_words(const page_facts *facts, page_texts *texts) {
    login_method login = page_login(facts);
    const char *method = login.name == NULL ? NULL : page_text_visible(texts, login.name);
    switch (login.kind) {
    case LOGIN_TOKEN:
        return (model_login){"token", "the token"};
    case LOGIN_KEY:
        return (model_login){"API key", "the API key"};
    case LOGIN_KEY_HELPER:
        return (model_login){"key of a helper", "the key of a helper"};
    case LOGIN_UNKNOWN_METHOD:
        return method == NULL ? (model_login){"your sign-in", "your sign-in"} : (model_login){method, method};
    default:
        return MODEL_CLAUDE_LOGIN;
    }
}

/** What the service is called that text names, as Claude Code does or by the variable that chooses it; NULL for none known. */
static const char *known_service(const char *text) {
    static const struct {
        const char *name;
        const char *variable;
        const char *said;
    } SERVICES[] = {{"bedrock", "CLAUDE_CODE_USE_BEDROCK", "Amazon Bedrock"},
                    {"vertex", "CLAUDE_CODE_USE_VERTEX", "Google Cloud's Agent Platform"},
                    {"foundry", "CLAUDE_CODE_USE_FOUNDRY", "Microsoft Foundry"}};
    for (size_t index = 0; text != NULL && index < sizeof SERVICES / sizeof *SERVICES; index++) {
        if (strcmp(text, SERVICES[index].name) == 0 || strcmp(text, SERVICES[index].variable) == 0) {
            return SERVICES[index].said;
        }
    }
    return NULL;
}

/** @implNote What Claude Code calls each service is not documented, so the variable that chooses it is looked at too. */
const char *login_service(const page_facts *facts, page_texts *texts) {
    login_method login = page_login(facts);
    const char *variable = json_text(login.setter, "variable");
    const char *named = known_service(login.name);
    const char *known = named != NULL ? named : known_service(variable);
    const char *name = login.name != NULL ? login.name : variable;
    if (login.kind != LOGIN_OTHER_SERVICE || known != NULL) {
        return login.kind == LOGIN_OTHER_SERVICE ? known : NULL;
    }
    return name == NULL ? "another provider"
                        : page_text_joined(texts, "another provider, ", page_text_visible(texts, name), NULL);
}

/** What sets it, as the end of a sentence. */
static const char *set_by(const claude_pages *pages, page_texts *texts, const cJSON *setter) {
    if (setter == NULL) {
        return "";
    }
    if (cJSON_IsTrue(member(setter, "isKept"))) {
        return ", which " CLAUDE_LABEL " keeps";
    }
    const char *whose = cJSON_IsTrue(member(setter, "isProjects")) ? "this folder's settings, " : "";
    return page_text_joined(texts, ", set by ", whose, setting_place(pages, texts, setter), NULL);
}

static const char *instead_said(login_kind kind) {
    return kind == LOGIN_TOKEN ? "a token" : kind == LOGIN_KEY ? "an API key" : "a key from a helper";
}

/** @implNote What cannot be read may hold the login a start then finds, so nothing is said against it. */
static const char *claude_sentence(const claude_pages *pages, page_texts *texts, const login_method *login, const char *until) {
    int is_unfound = !pages->facts.has_own_login && !is_login_unknown(&pages->facts);
    const char *left = is_unfound ? ", but cc starts without it" : "";
    if (cJSON_IsTrue(member(login->setter, "isProjects"))) {
        return page_text_joined(texts, "Claude login: there", set_by(pages, texts, login->setter), left, NULL);
    }
    return page_text_joined(texts, "Claude login: there", until == NULL ? "" : ", until ", until == NULL ? "" : until,
                            until == NULL ? "" : " at the latest", left, NULL);
}

const char *login_sentence(const claude_pages *pages, page_texts *texts, const char *until) {
    login_method login = page_login(&pages->facts);
    const char *service = login_service(&pages->facts, texts);
    switch (login.kind) {
    case LOGIN_NONE:
        return "Claude login: none";
    case LOGIN_CLAUDE:
        return claude_sentence(pages, texts, &login, until);
    case LOGIN_UNKNOWN_METHOD:
        return login.name == NULL
                   ? "Signed in, but " CLAUDE_LABEL " does not say how"
                   : page_text_joined(texts, "Signed in by a way cc does not know: ", page_text_visible(texts, login.name), NULL);
    default:
        return page_text_joined(texts, "Instead of a Claude login: ", service != NULL ? service : instead_said(login.kind),
                                set_by(pages, texts, login.setter), NULL);
    }
}
