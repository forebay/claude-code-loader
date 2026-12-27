#include "claude.h"

#include <stddef.h>

const claude_tier CLAUDE_TIERS[CLAUDE_TIER_COUNT] = {
    {"opus", "ANTHROPIC_DEFAULT_OPUS_MODEL", "ANTHROPIC_DEFAULT_OPUS_MODEL_NAME"},
    {CLAUDE_CHECK_TIER, CLAUDE_CHECK_TIER_VARIABLE, "ANTHROPIC_DEFAULT_SONNET_MODEL_NAME"},
    {"haiku", "ANTHROPIC_DEFAULT_HAIKU_MODEL", "ANTHROPIC_DEFAULT_HAIKU_MODEL_NAME"},
    {"fable", "ANTHROPIC_DEFAULT_FABLE_MODEL", "ANTHROPIC_DEFAULT_FABLE_MODEL_NAME"},
};

static const char *const AUTO_MODE_PROMPTLESS[] = {"config", "defaults", "help", "reset", NULL};
static const char *const SERVERS_PROMPTLESS[] = {"add",    "add-from-claude-desktop", "add-json", "get", "help", "list", "login", "logout",
                                                 "remove", "reset-project-choices",   NULL};
static const char *const PLUGINS_PROMPTLESS[] = {
    "autoremove", "configure", "details", "disable", "enable", "help",   "i",         "init", "install", "list",
    "marketplace", "new",      "prune",   "remove",  "restore-set-aside", "tag", "uninstall", "update", "validate", NULL};

const claude_word CLAUDE_WORDS[] = {
    {"accept-program", CLAUDE_WORD_WITHOUT_SETTINGS, NULL},
    {"agents", CLAUDE_WORD_BEHIND_SETTINGS, NULL},
    {"attach", CLAUDE_WORD_WITHOUT_SETTINGS, NULL},
    {"auth", CLAUDE_WORD_WITHOUT_SETTINGS, NULL},
    {"auto-mode", CLAUDE_WORD_BEHIND_SETTINGS, AUTO_MODE_PROMPTLESS},
    {"bridge", CLAUDE_WORD_BEFORE_SETTINGS, NULL},
    {"daemon", CLAUDE_WORD_WITHOUT_SETTINGS, NULL},
    {"doctor", CLAUDE_WORD_WITHOUT_SETTINGS, NULL},
    {"gateway", CLAUDE_WORD_WITHOUT_SETTINGS, NULL},
    {"import", CLAUDE_WORD_BEHIND_SETTINGS, NULL},
    {"install", CLAUDE_WORD_WITHOUT_SETTINGS, NULL},
    {"kill", CLAUDE_WORD_WITHOUT_SETTINGS, NULL},
    {"logs", CLAUDE_WORD_WITHOUT_SETTINGS, NULL},
    {"mcp", CLAUDE_WORD_BEHIND_SETTINGS, SERVERS_PROMPTLESS},
    {"plugin", CLAUDE_WORD_BEHIND_SETTINGS, PLUGINS_PROMPTLESS},
    {"plugins", CLAUDE_WORD_BEHIND_SETTINGS, PLUGINS_PROMPTLESS},
    {"project", CLAUDE_WORD_WITHOUT_SETTINGS, NULL},
    {"purge", CLAUDE_WORD_WITHOUT_SETTINGS, NULL},
    {"rc", CLAUDE_WORD_BEFORE_SETTINGS, NULL},
    {"remote", CLAUDE_WORD_BEFORE_SETTINGS, NULL},
    {"remote-control", CLAUDE_WORD_BEFORE_SETTINGS, NULL},
    {"respawn", CLAUDE_WORD_WITHOUT_SETTINGS, NULL},
    {"rm", CLAUDE_WORD_WITHOUT_SETTINGS, NULL},
    {"sandbox", CLAUDE_WORD_WITHOUT_SETTINGS, NULL},
    {"self-hosted-agent-proxy", CLAUDE_WORD_WITHOUT_SETTINGS, NULL},
    {"self-hosted-runner", CLAUDE_WORD_WITHOUT_SETTINGS, NULL},
    {"setup-token", CLAUDE_WORD_WITHOUT_SETTINGS, NULL},
    {"stop", CLAUDE_WORD_WITHOUT_SETTINGS, NULL},
    {"sync", CLAUDE_WORD_BEFORE_SETTINGS, NULL},
    {"ultrareview", CLAUDE_WORD_WITHOUT_SETTINGS, NULL},
    {"update", CLAUDE_WORD_WITHOUT_SETTINGS, NULL},
    {"upgrade", CLAUDE_WORD_WITHOUT_SETTINGS, NULL},
    {NULL, CLAUDE_WORD_BEHIND_SETTINGS, NULL}};

#define NOT_THROUGH_FOREBAY ", not through forebay."
#define AT_THE_VENDOR "This runs at Anthropic with your own Claude sign-in" NOT_THROUGH_FOREBAY

const claude_elsewhere CLAUDE_ELSEWHERE[] = {
    {"--cloud", AT_THE_VENDOR},
    {"--remote", AT_THE_VENDOR},
    {"ultrareview", AT_THE_VENDOR},
    {"--environment", "This runs on a self-hosted runner of your organization with your own Claude sign-in" NOT_THROUGH_FOREBAY},
    {"--desktop", "This opens the Claude Desktop app, which works with its own sign-in" NOT_THROUGH_FOREBAY},
    {"self-hosted-runner", "This runs cloud sessions of your organization on this computer" NOT_THROUGH_FOREBAY},
    {NULL, NULL}};

const char *const CLAUDE_VALUED_OPTIONS[] = {
    "--add-dir", "--advisor", "--agent", "--agent-color", "--agent-id", "--agent-name", "--agent-type", "--agents",
    "--allowed-tools", "--allowedTools", "--append-subagent-system-prompt", "--append-subagent-system-prompt-file",
    "--append-system-prompt", "--append-system-prompt-file", "--attach-serve", "--autocompact", "--betas", "--capacity",
    "--channels", "--checkout-stand-in", "--client-data-url", "--correlation-id",
    "--dangerously-load-development-channels", "--debug-file", "--deep-link-cwd-b64", "--deep-link-last-fetch",
    "--deep-link-repo", "--disallowed-tools", "--disallowedTools", "--effort", "--environment", "--fallback-model",
    "--fast-mode", "--file", "--forward-home-settings", "--handle-uri", "--inherit-permission-mode",
    "--initialize-fields", "--input-format", "--instruction-dirs", "--json-schema", "--launch-model-request",
    "--lead-shell-folder", "--lead-verify-key", "--managed-settings", "--max-budget-usd", "--max-thinking-tokens",
    "--max-turns", "--mcp-config", "--messaging-socket-path", "--metadata", "--model", "-n", "--name",
    "--on-branch", "--output-format", "--parent-session-id", "--permission-mode", "--permission-prompt-tool",
    "--permission-prompts", "--plan-mode-instructions", "--plugin-dir", "--plugin-dir-no-mcp", "--plugin-url",
    "--pool", "--prefill", "--prefill-b64", "--proactivity", "--project-config-root", "--ref",
    "--remote-control-session-name-prefix", "--resume-drops-turn", "--resume-session-at", "--rewind-files",
    "--runner-declares", "--sdk-url", "--session-began-as-copy", "--session-id", "--setting-sources", "--settings", "--spawn",
    "--system-prompt", "--system-prompt-file", "--system-prompt-snapshot", "--task-budget", "--team-name",
    "--teammate-mode", "--thinking", "--thinking-display", "--tools", "--tree-ready-file", "--watch-artifact",
    "--watch-artifact-no-autoreact", "--workload", NULL};

const char *const CLAUDE_OTHER_OPTIONS[] = {
    "--agents-view-if-allowed", "--allow-account-switch", "--allow-dangerously-skip-permissions",
    "--allow-other-models", "--await-claim", "--await-initialize", "--ax-screen-reader", "--background", "--bare",
    "--bg", "--brief", "-c", "--chrome", "--cloud", "--continue", "--create-session-in-dir", "-d", "--dangerously-skip-permissions", "--debug",
    "--debug-to-stderr", "--deep-link-origin", "--desktop", "--disable-slash-commands", "--enable-auth-status",
    "--enable-auto-mode", "--exclude-dynamic-system-prompt-sections", "--fork-session", "--forward-subagent-text",
    "--from-pr", "-h", "--help", "--hold-repository-while-parked", "--host-auth-is-org-sign-in", "--ide",
    "--ignore-persisted-trust", "--include-hook-events", "--include-partial-messages",
    "--include-unsupported-models", "--init", "--init-only", "--maintenance", "--managed-settings-in-initialize",
    "--no-chrome", "--no-create-session-in-dir", "--no-session-persistence", "-p", "--plan-mode-required", "--print", "--prompt-suggestions",
    "-r", "--rc", "--remote", "--remote-control", "--replay-user-messages", "--reply-on-resume", "--restricted",
    "--resume", "--safe-mode", "--self-hosted-runner-wizard", "--session-mirror", "--stand-in-rules-from-checkout",
    "--strict-mcp-config", "--teleport", "--tmux", "-v", "--verbose", "--version", "-w", "--worktree", NULL};
