# claude-code-loader

Starts Claude Code through spisor, so it can use models of other AI providers beside Anthropic's.

It adds the command `cc`, also under the names `ccl` and `claude-code-loader`. `cc` opens an interface in the terminal to
choose providers and models, and starts Claude Code from there with
[claude-code-proxy](https://github.com/forebay/claude-code-proxy) in front of it. The proxy sends each request to the
provider that serves the model.

## Usage

`cc` on its own opens the interface, whose first entry starts Claude Code. With words after it, such as `cc --continue`,
or without a terminal, it starts Claude Code with those words at once. A first word `loader` is for the loader itself:
`cc loader` opens the interface, and `cc loader models`, `sessions`, `providers`, `accounts` or `plugins` opens it there.
`cc -- loader` hands even that word to Claude Code. With no provider, and while no model is chosen, Claude Code runs as it does on its own.

## An address of your own

With `ANTHROPIC_BASE_URL` set, in your environment, in the `env` of one of Claude Code's settings files, those your
organization manages included, or in what you give to `--settings`, `cc` starts nothing: what you sign in with there would go to another address, or Claude Code would go past your providers. To go on using
that address, set `upstream` of `claude-code-proxy` to it, where requests no provider answers go, and take the variable out of
the settings file. Otherwise unset it. A settings file `cc` cannot read as JSON stops it too, and the message names the file
to repair.

Inside a session of `cc`, commands that go past your providers, such as `cc doctor` or `cc --cloud`, use that address with
whatever you sign in with, an `apiKeyHelper` included. Where the address is not known there any more, `cc` leaves it out with
your key, your token and your own headers, and says so. It starts nothing then if a settings file holds a key, a token or a
helper and no address, since Claude Code would send that to Anthropic, or if it cannot read a settings file. Run the
command in a window outside the session in both cases.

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

## Part of

- **spisor** installs and runs plugins for AI tools. Its program `spisor-host`, in
  [spisor/library](https://github.com/spisor/library), reads this loader, installs Claude Code's part and makes `cc`.
- **forebay** is the AI proxy built on it: a loader for each tool, a proxy for each tool, and connectors, which reach the providers.
  [opencode-loader](https://github.com/forebay/opencode-loader) does for OpenCode what this one does for Claude Code.

## State

Not released, and nobody has it installed yet. The npm package `claude-code-loader` 1.13.0 is an older, different program
and not this one.

## What is in here

- `standard.json` is the loader as it is installed today. It says where Claude Code keeps its files, which variables point it at the proxy,
  which hooks and settings `spisor-host` writes for it, and that it needs `claude-code-proxy`.
- `scripts/` builds what the tests run and packs `standard.json` into the bundle that gets installed.
- `host.json` and the C files below `src/` are the loader as a program of its own, which is being built and will replace
  `standard.json`. It registers itself with Claude Code and starts it, handed settings of its own
  (`src/session_file.h`) that hold it to the proxy. Its hook keeps the last 200 sessions you started, each with its
  folder, time, model and the title you gave it, in `hosts/claude-code-loader/sessions.json` of spisor's state folder,
  and nothing you wrote in them. Each stands in a file of its own beside it first,
  `sessions.waiting.<time>-<number>.json`, and stays there until the next one starts when another program holds the record.
  `src/claude.h` holds every name of Claude Code's, and `src/environment/` makes the environment Claude Code starts with, whose test compares it with
  launches recorded from the loader as it is installed.
- The TypeScript files below `src/` and `test/` are the tests of the loader as it is installed. They install the loader into a temporary home and start `cc` with a fake
  Claude Code.

## Build and test

You need Node.js 24 or newer, CMake, a C compiler and [naula](https://github.com/naula/naula), which checks out the other
repositories at the commits `repo.json` names.

```
naula siblings
npm ci --prefix siblings/typescript
npm run build --prefix siblings/typescript
npm ci
npm test
```

The program is built from its own `CMakeLists.txt`, with its tests:

```
cmake -S . -B build
cmake --build build
ctest --test-dir build
```

On Windows the test that installs `cc` runs only on GitHub's machines, since it changes the `PATH` of the user.

## Docs

How `spisor-host` installs a loader and starts its tool is described in
[spisor/library's CONTENT.md](https://github.com/spisor/library/blob/main/CONTENT.md), and what the proxy does with a
request in [claude-code-proxy's](https://github.com/forebay/claude-code-proxy/blob/main/CONTENT.md).

## License

[![MIT License](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
