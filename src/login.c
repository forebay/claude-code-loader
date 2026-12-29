#include "login.h"

#include <string.h>

#include "claude.h"
#include "cli/refusal.h"
#include "program/command_answer.h"
#include "said.h"
#include "text.h"

#define LOGIN_MILLISECONDS 30000

static const char *const WORDS[] = {"auth", "status", NULL};

static cJSON *read_login(const spisor_program_asked_place *place, const cli_quiet_answer *said, cJSON **refusal) {
    static const char *const SIGN_IN[2] = {"auth", "login"};
    cJSON *status = spisor_program_said_json(said, CLAUDE_BINARY " auth status", refusal);
    (void)place;
    if (status == NULL) {
        return NULL;
    }
    const cJSON *is_there = member(status, "loggedIn");
    cJSON *login = NULL;
    if (!cJSON_IsBool(is_there)) {
        const char *message = "claude auth status does not say whether you are signed in";
        *refusal = cli_refusal(&message, 1, "update Claude Code, or this loader when Claude Code is newer");
    } else {
        login = cJSON_CreateObject();
        login = whole_or_nothing(login, cJSON_AddBoolToObject(login, "isThere", cJSON_IsTrue(is_there)) != NULL &&
                                            add_text_or_null(login, "method", status, "authMethod") &&
                                            add_text_or_null(login, "provider", status, "apiProvider") &&
                                            add_text_or_null(login, "endsAt", status, "loginExpiresAt") &&
                                            add_text_or_null(login, "folder", status, "configDirectory") &&
                                            add_text_or_null(login, "keySource", status, "apiKeySource") &&
                                            add_new_item(login, "signIn", cJSON_CreateStringArray(SIGN_IN, 2)));
    }
    cJSON_Delete(status);
    return login;
}

const spisor_program_question CLAUDE_LOGIN_QUESTION = {WORDS, LOGIN_MILLISECONDS, read_login, 0, 0};

int ask_login_of(spisor_program_asker *asker, const cJSON *application) {
    const char *state = json_text(application, "state");
    return state != NULL && strcmp(state, "usable") == 0 && spisor_program_ask(asker, NULL);
}
