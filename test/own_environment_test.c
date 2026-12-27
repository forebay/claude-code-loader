#include <stdio.h>

#include "check.h"
#include "environment/own_environment.h"
#include "system.h"

/** @file What a `cc` around this one gave its session is not taken for the user's own. */

#define DOOR "http://127.0.0.1:40001/secret"
#define PLACEHOLDER "sk-placeholder"

static void expect_own(const char *environment, const char *expected, const char *label) {
    static const front_door FRONT_DOOR = {DOOR, "Bearer " PLACEHOLDER};
    cJSON *given = cJSON_Parse(environment);
    cJSON *own = users_own_environment(given, &FRONT_DOOR);
    char *text = cJSON_PrintUnformatted(own);
    check_text(text, expected, label);
    cJSON_free(text);
    cJSON_Delete(own);
    cJSON_Delete(given);
}

int main(void) {
    expect_own("{\"PATH\":\"/bin\",\"ANTHROPIC_BASE_URL\":\"" DOOR "\",\"ANTHROPIC_AUTH_TOKEN\":\"" PLACEHOLDER "\"}",
               "{\"PATH\":\"/bin\"}", "what a cc gave");
    expect_own("{\"ANTHROPIC_BASE_URL\":\"http://localhost:40001\",\"ANTHROPIC_AUTH_TOKEN\":\"sk-own\"}",
               "{\"ANTHROPIC_AUTH_TOKEN\":\"sk-own\"}", "a token of the user's own beside our address");
    expect_own("{\"ANTHROPIC_BASE_URL\":\"http://127.0.0.1:50002/other\",\"ANTHROPIC_AUTH_TOKEN\":\"" PLACEHOLDER "\"}",
               "{}", "the address the front door had when the cc around this one started");
    expect_own("{\"ANTHROPIC_BASE_URL\":\"https://models.example\",\"ANTHROPIC_AUTH_TOKEN\":\"sk-own\"}",
               "{\"ANTHROPIC_BASE_URL\":\"https://models.example\",\"ANTHROPIC_AUTH_TOKEN\":\"sk-own\"}", "the user's own");
    if (IS_WINDOWS) {
        expect_own("{\"Anthropic_Base_Url\":\"" DOOR "\",\"anthropic_auth_token\":\"" PLACEHOLDER "\"}", "{}",
                   "names in another case, which are the same there");
    }
    return check_summary("own_environment_test");
}
