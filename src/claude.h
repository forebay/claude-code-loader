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
/** Headers Claude Code sends with every request, one "name: value" a line. */
#define CLAUDE_HEADERS_VARIABLE "ANTHROPIC_CUSTOM_HEADERS"
#define CLAUDE_TOKEN_VARIABLE "ANTHROPIC_AUTH_TOKEN"
#define CLAUDE_TOKEN_PREFIX "Bearer "

#define CLAUDE_KEY_VARIABLE "ANTHROPIC_API_KEY"
#define CLAUDE_LOGIN_TOKEN_VARIABLE "CLAUDE_CODE_OAUTH_TOKEN"
#define CLAUDE_STATE_FILE ".claude.json"
/** The name it had before, in the folder of the settings files, which goes before the other while anything is in it. */
#define CLAUDE_OLDER_STATE_FILE ".config.json"
#define CLAUDE_STATE_FILE_ACCOUNT "oauthAccount"
#define CLAUDE_STATE_FILE_KEY "primaryApiKey"
#define CLAUDE_TOKEN_HOME_VARIABLE "CLAUDE_SECURESTORAGE_CONFIG_DIR"
#define CLAUDE_TOKEN_FILE ".credentials.json"
#define CLAUDE_TOKEN_FILE_LOGIN "claudeAiOauth"
#define CLAUDE_MODEL_SCOPE "user:inference"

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
/** What names the model of that check, before the variable of its tier does. */
#define CLAUDE_CHECK_VARIABLE "CLAUDE_CODE_AUTO_MODE_MODEL"
#define CLAUDE_CHECK_TIER_VARIABLE "ANTHROPIC_DEFAULT_SONNET_MODEL"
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

/** Where Claude Code keeps what goes on without a window, a folder for each. */
#define CLAUDE_JOBS_FOLDER "jobs"
#define CLAUDE_JOB_FILE "state.json"
/** What each has a session of these go on, the one its next argument calls. */
#define CLAUDE_WAKING_WORDS {"attach", "respawn"}
#define CLAUDE_EVERY_JOB_ARGUMENT "--all"
/** The folder for its own files, in place of the system's for such. */
#define CLAUDE_TEMPORARY_VARIABLE "CLAUDE_CODE_TMPDIR"
#define CLAUDE_TEMPORARY_FOLDER "claude"

/** Each has a session go on without the program that started it. */
#define CLAUDE_BACKGROUND_ARGUMENTS {"--bg", "--background"}

/** Logins by a profile of Anthropic's own tool and by an identity token, each named by the variable that chooses it. */
#define CLAUDE_OTHER_LOGINS {"ANTHROPIC_PROFILE", "ANTHROPIC_FEDERATION_RULE_ID"}

#define CLAUDE_SETTINGS_FILE "settings.json"
#define CLAUDE_LOCAL_SETTINGS_FILE "settings.local.json"
#define CLAUDE_SETTINGS_ARGUMENT "--settings"
#define CLAUDE_SOURCES_ARGUMENT "--setting-sources"
/** Has Claude Code read the project's settings files from the folder behind it. */
#define CLAUDE_PROJECT_ROOT_ARGUMENT "--project-config-root"
/** Started so, or with the variable switched on, Claude Code goes by no account and no login but a key and a token. */
#define CLAUDE_BARE_ARGUMENT "--bare"
/** Has Claude Code go by none of the user's and the project's settings files. */
#define CLAUDE_RESTRICTED_ARGUMENT "--restricted"
#define CLAUDE_BARE_VARIABLE "CLAUDE_CODE_SIMPLE"

/** Switched on, each has Claude Code ask that service and look at no CLAUDE_ADDRESS_VARIABLE. */
#define CLAUDE_OTHER_SERVICES                                                                                          \
    {"CLAUDE_CODE_USE_BEDROCK", "CLAUDE_CODE_USE_VERTEX", "CLAUDE_CODE_USE_FOUNDRY", "CLAUDE_CODE_USE_MANTLE",           \
     "CLAUDE_CODE_USE_ANTHROPIC_AWS", "CLAUDE_CODE_USE_ANTHROPIC_GOOGLE_CLOUD"}
/** The socket Claude Code sends every request to in place of the address. */
#define CLAUDE_SOCKET_VARIABLE "ANTHROPIC_UNIX_SOCKET"

/**
 * Set to 1 for a program that starts Claude Code and decides whom it asks: Claude Code then takes no address, service,
 * proxy, header, model or login from the `env` of any settings, a file or `--settings`, also of one written meanwhile,
 * starts no key helper and goes by no account, and keeps the tokens in its variables from the programs it starts.
 *
 * @implNote Documented for that under https://code.claude.com/docs/en/env-vars, read on 2026-12-27, and measured with
 * Claude Code 2.1.358 on Windows. claude_options_test looks for it in the
 * lines of that page recorded in test/recorded/claude-<version>/variables.txt: recorded anew with the options of a version,
 * the test fails when it is documented no longer.
 */
#define CLAUDE_HOST_VARIABLE "CLAUDE_CODE_PROVIDER_MANAGED_BY_HOST"
/** What the variables begin with that name a model or go with every request, and name no login and no address. */
#define CLAUDE_MODEL_PREFIXES                                                                                          \
    {"ANTHROPIC_MODEL",  "ANTHROPIC_DEFAULT_", "ANTHROPIC_SMALL_FAST_MODEL", "ANTHROPIC_CUSTOM_MODEL_OPTION",            \
     "ANTHROPIC_BETAS", "ANTHROPIC_CUSTOM_HEADERS", "CLAUDE_CODE_SUBAGENT_MODEL"}

/**
 * The options of Claude Code 2.1.358, its hidden ones included, each list ending with NULL: those whose next word is their
 * value whatever it looks like, and those that take none, or one only when it does not begin with a dash.
 *
 * @implNote For a later version, write what `claude --help | grep "^  -"` prints to `test/recorded/claude-<version>/options.txt`
 * in place of the old one and name it in `test/CMakeLists.txt`: claude_options_test then says which options are new or read
 * differently. The hidden ones it cannot know of stand in Claude Code's own program alone.
 */
extern const char *const CLAUDE_VALUED_OPTIONS[];
extern const char *const CLAUDE_OTHER_OPTIONS[];

/** How settings of this program's own reach what a first word of Claude Code's starts. */
typedef enum claude_word_kind {
    /** In front of it, as of every word that is none of these. */
    CLAUDE_WORD_BEHIND_SETTINGS,
    /** None do: it sends no prompt, or has a session send one that goes by the settings it was started with. */
    CLAUDE_WORD_WITHOUT_SETTINGS,
    CLAUDE_WORD_BEFORE_SETTINGS
} claude_word_kind;

typedef struct claude_word {
    const char *name;
    claude_word_kind kind;
    /** The words behind it with which it is CLAUDE_WORD_WITHOUT_SETTINGS all the same, ending with NULL; NULL for none. */
    const char *const *promptless;
} claude_word;

/**
 * The words of Claude Code 2.1.358 that are no prompt when they stand first, ending with one of no name. They count there
 * alone, spelled so.
 *
 * @implNote Measured on Windows and Linux: with `--settings` in front of one that reads its arguments itself, as `logs`, the
 * word is a prompt, and `remote-control` starts nothing. Record a later version as with CLAUDE_VALUED_OPTIONS above, in
 * words.txt what `claude --help` prints from "Commands:" on and in documented-words.txt the first cells of
 * https://code.claude.com/docs/en/cli-reference.md that begin with "| `claude ".
 */
extern const claude_word CLAUDE_WORDS[];

/** What has work done where nothing of this program's reaches, and what the user is told of it. */
typedef struct claude_elsewhere {
    const char *name;
    const char *told;
} claude_elsewhere;

/** Options, and words that count as those of CLAUDE_WORDS, ending with one of no name. */
extern const claude_elsewhere CLAUDE_ELSEWHERE[];

#define CLAUDE_ENVIRONMENT_SETTING "env"
/** The rules of an organization, the user and a repository for what a tool may do, each "Tool(pattern)". */
#define CLAUDE_PERMISSIONS_SETTING "permissions"
#define CLAUDE_MODE_SETTING "defaultMode"
/** The two modes that ask the user nothing, and the settings among the permissions that switch each off with "disable". */
#define CLAUDE_AUTO_MODE "auto"
#define CLAUDE_BYPASS_MODE "bypassPermissions"
#define CLAUDE_NO_AUTO_SETTING "disableAutoMode"
#define CLAUDE_NO_BYPASS_SETTING "disableBypassPermissionsMode"
#define CLAUDE_SWITCHED_OFF "disable"
#define CLAUDE_PERMISSION_LISTS {"allow", "ask", "deny"}
#define CLAUDE_SANDBOX_SETTING "sandbox"
#define CLAUDE_SANDBOX_PATH_LISTS {"allowWrite", "denyWrite", "denyRead", "allowRead", "ask"}
/** A command Claude Code runs for a key to sign in with. */
#define CLAUDE_KEY_HELPER_SETTING "apiKeyHelper"
/** What an organization sets of these Claude Code does not go by while CLAUDE_HOST_VARIABLE is set. */
#define CLAUDE_MODEL_SETTINGS {"model", "fallbackModel", "modelPicker", "modelOverrides"}
/** Either has the user sign in to a gateway of an organization, whose token goes before every other login. */
#define CLAUDE_LOGIN_METHOD_SETTING "forceLoginMethod"
#define CLAUDE_GATEWAY_METHOD "gateway"
#define CLAUDE_GATEWAY_SETTING "forceLoginGatewayUrl"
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
#define CLAUDE_HOOKS_SETTING "hooks"
#define CLAUDE_HOOK_COMMAND "command"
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
