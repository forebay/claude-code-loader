#ifndef FRONT_DOOR_H
#define FRONT_DOOR_H

/** @file The plugin Claude Code's requests go through, as host.json names it, and its settings this program reads. */

#define FRONT_DOOR_PLUGIN "claude-code-proxy"
/** Where it listens, spelled as in the address Claude Code is handed. */
#define FRONT_DOOR_HOST "127.0.0.1"
#define FRONT_DOOR_AUTHORIZATION_SETTING "proxy.placeholderAuthorization"
#define FRONT_DOOR_UPSTREAM_SETTING "upstream"
#define FRONT_DOOR_UPSTREAM "the setting " FRONT_DOOR_UPSTREAM_SETTING " of " FRONT_DOOR_PLUGIN
#define FRONT_DOOR_MODEL_MAP_SETTING "routing.modelMap"
#define FRONT_DOOR_MODEL_MAP "the setting " FRONT_DOOR_MODEL_MAP_SETTING " of " FRONT_DOOR_PLUGIN

#endif
