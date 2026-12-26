#include "settled_login.h"

#include "environment/address.h"
#include "environment/settings_layers.h"

int is_own_login_settled(const claude_session *session, const cJSON *layers, const char *placeholder, int *is_out_of_memory) {
    cJSON *settled = environment_with_logins_of(session->environment, layers);
    if (settled == NULL) {
        *is_out_of_memory = 1;
        return 0;
    }
    int is_bare = is_bare_mode(session, settled);
    const settled_logins logins = {settled, has_key_helper(layers, is_bare), is_bare};
    int is_there = has_settled_login(&logins, placeholder, session->is_on_mac, is_out_of_memory);
    cJSON_Delete(settled);
    return is_there;
}
