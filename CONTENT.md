The loader standard that runs Claude Code on spisor-host. It is data, `standard.json`: the application, its `cc` command,
the entry in Claude Code's settings and the plugin it requires, `claude-code-proxy`.

## Usage

`cc` starts Claude Code with the arguments you give it. A provider you installed gets an account with
`spisor-host action claude-code-loader <provider> login`. With no provider, Claude Code runs as it does on its own.

## What goes to Anthropic past your provider

Claude Code sends some things straight to Anthropic, whoever answers your prompts. While a provider serves the session, `cc`
switches them off:

| setting | what it switches off | when it is off unless you say otherwise |
| --- | --- | --- |
| `variables.DISABLE_FEEDBACK_COMMAND` | `/feedback`, `/bug` and `/share`, which send the conversation | always |
| `variables.CLAUDE_CODE_DISABLE_FEEDBACK_SURVEY` | the survey, which can send the conversation | always |
| `variables.DISABLE_ERROR_REPORTING` | reports of Claude Code's own errors | always |
| `variables.DISABLE_TELEMETRY` | usage statistics | while you are not logged in to Claude |

`true` in `~/.claude/config/settings.json` keeps one off, `false` leaves it on, whether you are logged in or not:

```json
{ "variables": { "DISABLE_TELEMETRY": true } }
```

Telemetry stays on with a Claude login because Claude Code then turns features on by flags it fetches, and it fetches none
without telemetry. There is no switch for the statistics alone. Without a login it cannot fetch them anyway. Who switches
telemetry off with a login gives up, among others:

- `/ship`, `/steward`, `/import`, `/restart`, `/skill-doctor`, `/big-bets`, `/project`, `/tags`, `/notifications`, `/access`
  and ultrareview
- the keyboard shortcuts for the effort level, and archiving a session from the picker
- skills and events from MCP servers, MCP tasks from a subagent, file transfers to a connector, channels and the advisor
- what a plugin may do, shown in its details and as a warning when you install it

[Claude Code's own list](https://code.claude.com/docs/en/env-vars#features-that-need-feature-flag-fetching) is the current
one. Remote Control never works through `cc`, since it needs Anthropic's own address.

Do not set `DISABLE_TELEMETRY=0` in your shell to have telemetry: Claude Code takes any value, `0` and `false` included, as
off. A variable you set yourself is never changed.
