#ifndef CLAUDE_H
#define CLAUDE_H

/** @file Every name of Claude Code's this program knows: its files, its variables, its tiers and its numbers. */

#define CLAUDE_LABEL "Claude Code"
#define CLAUDE_BINARY "claude"

#define CLAUDE_HOME_OVERRIDE_VARIABLE "HUB_CLAUDE_DIR"
#define CLAUDE_HOME_VARIABLE "CLAUDE_CONFIG_DIR"
#define CLAUDE_HOME_FOLDER ".claude"
#define CLAUDE_OTHER_HOME_FOLDER ".config/claude"

#define CLAUDE_ADDRESS_VARIABLE "ANTHROPIC_BASE_URL"
#define CLAUDE_TOKEN_VARIABLE "ANTHROPIC_AUTH_TOKEN"
#define CLAUDE_TOKEN_PREFIX "Bearer "

#define CLAUDE_KEY_VARIABLE "ANTHROPIC_API_KEY"
#define CLAUDE_LOGIN_TOKEN_VARIABLE "CLAUDE_CODE_OAUTH_TOKEN"
#define CLAUDE_STATE_FILE ".claude.json"
#define CLAUDE_STATE_FILE_ACCOUNT "oauthAccount"
#define CLAUDE_STATE_FILE_KEY "primaryApiKey"
#define CLAUDE_TOKEN_HOME_VARIABLE "CLAUDE_SECURESTORAGE_CONFIG_DIR"
#define CLAUDE_TOKEN_FILE ".credentials.json"
#define CLAUDE_TOKEN_FILE_LOGIN "claudeAiOauth"

#define CLAUDE_SETTINGS_FILE "settings.json"
#define CLAUDE_ENABLED_PLUGINS_SETTING "enabledPlugins"
#define CLAUDE_MARKETPLACES_SETTING "extraKnownMarketplaces"

#define CLAUDE_PLUGIN_FOLDER ".claude-plugin"
#define CLAUDE_MARKETPLACE_FILE "marketplace.json"
#define CLAUDE_PLUGIN_FILE "plugin.json"
#define CLAUDE_HOOKS_FOLDER "hooks"
#define CLAUDE_HOOKS_FILE "hooks.json"
#define CLAUDE_START_EVENT "SessionStart"
#define CLAUDE_START_ANEW "startup|resume"

#endif
