#include "settled_login.h"

#include "environment/settings_layers.h"
#include "own_login.h"

int is_own_login_settled(const cJSON *environment, const cJSON *layers, const char *placeholder, int is_on_mac,
                         int *is_out_of_memory) {
    cJSON *settled = environment_with_logins_of(environment, layers);
    *is_out_of_memory |= settled == NULL;
    int is_there = settled != NULL && (has_key_helper(layers) || has_own_login(settled, placeholder, is_on_mac, is_out_of_memory));
    cJSON_Delete(settled);
    return is_there;
}
