#include "claude.h"

#include <stddef.h>

const claude_tier CLAUDE_TIERS[CLAUDE_TIER_COUNT] = {
    {"opus", "ANTHROPIC_DEFAULT_OPUS_MODEL", "ANTHROPIC_DEFAULT_OPUS_MODEL_NAME"},
    {"sonnet", "ANTHROPIC_DEFAULT_SONNET_MODEL", "ANTHROPIC_DEFAULT_SONNET_MODEL_NAME"},
    {"haiku", "ANTHROPIC_DEFAULT_HAIKU_MODEL", "ANTHROPIC_DEFAULT_HAIKU_MODEL_NAME"},
    {"fable", "ANTHROPIC_DEFAULT_FABLE_MODEL", "ANTHROPIC_DEFAULT_FABLE_MODEL_NAME"},
};

const char *const CLAUDE_VALUED_OPTIONS[] = {
    "--add-dir", "--advisor", "--agent", "--agent-color", "--agent-id", "--agent-name", "--agent-type", "--agents",
    "--allowed-tools", "--allowedTools", "--append-subagent-system-prompt", "--append-subagent-system-prompt-file",
    "--append-system-prompt", "--append-system-prompt-file", "--attach-serve", "--autocompact", "--betas",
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
    "--runner-declares", "--sdk-url", "--session-began-as-copy", "--session-id", "--setting-sources", "--settings",
    "--system-prompt", "--system-prompt-file", "--system-prompt-snapshot", "--task-budget", "--team-name",
    "--teammate-mode", "--thinking", "--thinking-display", "--tools", "--tree-ready-file", "--watch-artifact",
    "--watch-artifact-no-autoreact", "--workload", NULL};

const char *const CLAUDE_OTHER_OPTIONS[] = {
    "--agents-view-if-allowed", "--allow-account-switch", "--allow-dangerously-skip-permissions",
    "--allow-other-models", "--await-claim", "--await-initialize", "--ax-screen-reader", "--background", "--bare",
    "--bg", "--brief", "-c", "--chrome", "--cloud", "--continue", "-d", "--dangerously-skip-permissions", "--debug",
    "--debug-to-stderr", "--deep-link-origin", "--desktop", "--disable-slash-commands", "--enable-auth-status",
    "--enable-auto-mode", "--exclude-dynamic-system-prompt-sections", "--fork-session", "--forward-subagent-text",
    "--from-pr", "-h", "--help", "--hold-repository-while-parked", "--host-auth-is-org-sign-in", "--ide",
    "--ignore-persisted-trust", "--include-hook-events", "--include-partial-messages",
    "--include-unsupported-models", "--init", "--init-only", "--maintenance", "--managed-settings-in-initialize",
    "--no-chrome", "--no-session-persistence", "-p", "--plan-mode-required", "--print", "--prompt-suggestions",
    "-r", "--rc", "--remote", "--remote-control", "--replay-user-messages", "--reply-on-resume", "--restricted",
    "--resume", "--safe-mode", "--self-hosted-runner-wizard", "--session-mirror", "--stand-in-rules-from-checkout",
    "--strict-mcp-config", "--teleport", "--tmux", "-v", "--verbose", "--version", "-w", "--worktree", NULL};
