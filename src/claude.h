#ifndef CLAUDE_H
#define CLAUDE_H

/** @file Every name of Claude Code's this program knows: its files, its variables, its tiers and its numbers. */

#define CLAUDE_LABEL "Claude Code"
#define CLAUDE_BINARY "claude"
/** Below it `claude auth status`, which a page asks by itself, could sign the user out or hold the next session up. */
#define CLAUDE_LOWEST_VERSION "2.1.325"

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

/** What Claude Code asks for a tier by, and the variables it reads for its model and for the name it shows. */
typedef struct claude_tier {
    const char *name;
    const char *model_variable;
    const char *name_variable;
} claude_tier;

#define CLAUDE_TIER_COUNT 4
extern const claude_tier CLAUDE_TIERS[CLAUDE_TIER_COUNT];

#define CLAUDE_MODEL_VARIABLE "ANTHROPIC_MODEL"
#define CLAUDE_START_TIER_VARIABLE "ANTHROPIC_DEFAULT_MODEL"
#define CLAUDE_START_TIER "opus"
/** The tier auto mode asks for its check of what Claude Code is about to do. */
#define CLAUDE_CHECK_TIER "sonnet"
/** What the ids of Claude Code's own models begin with. */
#define CLAUDE_OWN_MODELS "claude-"

#define CLAUDE_MODELS_PATH "/v1/models"
#define CLAUDE_LISTED_WINDOW "max_input_tokens"
#define CLAUDE_LISTED_REPLY "max_tokens"

/** The context of a session, in tokens, and what is assumed of a model that does not say. */
#define CLAUDE_WINDOW_VARIABLE "CLAUDE_CODE_MAX_CONTEXT_TOKENS"
#define CLAUDE_ASSUMED_WINDOW 200000
#define CLAUDE_SMALLEST_USABLE_WINDOW 45000

/** The longest reply, which is told only below a window that Claude Code's own would crowd, as a share of it. */
#define CLAUDE_REPLY_VARIABLE "CLAUDE_CODE_MAX_OUTPUT_TOKENS"
#define CLAUDE_REPLY_BELOW_WINDOW 100000
#define CLAUDE_REPLY_SHARE 0.25

/**
 * The window Claude Code shortens a conversation at, from CLAUDE_LEAST_SHORTENING on, which it does CLAUDE_SHORTENING_KEPT
 * tokens before its end; from CLAUDE_SHORTENING_UNNEEDED on it does so by itself. The percentage counts of that window
 * without its last CLAUDE_SHORTENING_PERCENT_KEPT tokens.
 */
#define CLAUDE_SHORTENING_VARIABLE "CLAUDE_CODE_AUTO_COMPACT_WINDOW"
#define CLAUDE_LEAST_SHORTENING 100000
#define CLAUDE_SHORTENING_KEPT 33000
#define CLAUDE_SHORTENING_UNNEEDED 400000
#define CLAUDE_SHORTENING_PERCENT_VARIABLE "CLAUDE_AUTOCOMPACT_PCT_OVERRIDE"
#define CLAUDE_SHORTENING_PERCENT_KEPT 20000

/** Variables that switch something off by being set, each with whether a user with a login of their own keeps it. */
#define CLAUDE_SESSION_SWITCHES                                                                                       \
    {"DISABLE_FEEDBACK_COMMAND", 0}, {"CLAUDE_CODE_DISABLE_FEEDBACK_SURVEY", 0}, {"DISABLE_ERROR_REPORTING", 0},      \
        {"DISABLE_TELEMETRY", 1}

#define CLAUDE_SETTINGS_FILE "settings.json"
#define CLAUDE_LOCAL_SETTINGS_FILE "settings.local.json"
#define CLAUDE_SETTINGS_ARGUMENT "--settings"
#define CLAUDE_SOURCES_ARGUMENT "--setting-sources"
/** Started so, or with the variable switched on, Claude Code goes by no account and no login but a key and a token. */
#define CLAUDE_BARE_ARGUMENT "--bare"
#define CLAUDE_BARE_VARIABLE "CLAUDE_CODE_SIMPLE"

/**
 * The options of Claude Code 2.1.358, its hidden ones included, each list ending with NULL: those whose next word is their
 * value whatever it looks like, and those that take none, or one only when it does not begin with a dash.
 */
extern const char *const CLAUDE_VALUED_OPTIONS[];
extern const char *const CLAUDE_OTHER_OPTIONS[];

#define CLAUDE_ENVIRONMENT_SETTING "env"
/** A command Claude Code runs for a key to sign in with. */
#define CLAUDE_KEY_HELPER_SETTING "apiKeyHelper"
/** What an organization sets of these says how its settings are read, and is none of them. */
#define CLAUDE_MANAGING_SETTINGS {"managedSourcesBehavior", "wslInheritsWindowsSettings"}
/** What settings answer for the servers a project brings: all of them, and those of these names, approved and rejected. */
#define CLAUDE_ALL_SERVERS_SETTING "enableAllProjectMcpServers"
#define CLAUDE_APPROVED_SERVERS_SETTING "enabledMcpjsonServers"
#define CLAUDE_REJECTED_SERVERS_SETTING "disabledMcpjsonServers"
#define CLAUDE_ENABLED_PLUGINS_SETTING "enabledPlugins"
#define CLAUDE_MARKETPLACES_SETTING "extraKnownMarketplaces"

#define CLAUDE_PLUGIN_FOLDER ".claude-plugin"
#define CLAUDE_MARKETPLACE_FILE "marketplace.json"
#define CLAUDE_PLUGIN_FILE "plugin.json"
#define CLAUDE_HOOKS_FOLDER "hooks"
#define CLAUDE_HOOKS_FILE "hooks.json"
#define CLAUDE_START_EVENT "SessionStart"
/**
 * The starts at which there may be a session nobody knows of, and those a launch makes.
 *
 * @implNote Seen with Claude Code 2.1.358: `/clear` and a fork go on under a new id, and `--fork-session` is a launch. Its
 * fifth, `compact`, keeps the id and comes in the middle of the work, a subagent's too, so nothing of ours is to run there.
 */
#define CLAUDE_SESSION_STARTS "startup|resume|clear|fork"
#define CLAUDE_LAUNCH_STARTS "startup|resume|fork"

#endif
