#ifndef SERVER_ADDRESS_H
#define SERVER_ADDRESS_H

#include "cJSON.h"

/**
 * What can be shown of where server, one of `mcpServers`, is, as claude_servers says, freed by the caller; empty when it
 * names nothing, NULL when memory runs out.
 */
char *server_address(const cJSON *server);

#endif
