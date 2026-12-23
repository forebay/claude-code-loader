It adds one command, `cc`. `cc` starts Claude Code with [claude-code-proxy](https://github.com/forebay/claude-code-proxy)
in front of it, and the proxy sends each request to the provider that serves the model.

## Usage

`cc` starts Claude Code with the arguments you give it. A provider you installed gets an account with
`spisor-host action claude-code-loader <provider> login`. With no provider, Claude Code runs as it does on its own.

## Part of

- **spisor** installs and runs plugins for AI tools. Its program `spisor-host`, in
  [spisor/library](https://github.com/spisor/library), reads this loader, installs Claude Code's part and makes `cc`.
- **forebay** is the AI proxy built on it: a loader for each tool, a proxy for each tool, and the providers as plugins.
  [opencode-loader](https://github.com/forebay/opencode-loader) does for OpenCode what this one does for Claude Code.

## State

Not released, and nobody has it installed yet. The npm package `claude-code-loader` 1.13.0 is an older, different program
and not this one.

## What is in here

- `standard.json` is the whole loader. It says where Claude Code keeps its files, which variables point it at the proxy,
  which hooks and settings `spisor-host` writes for it, and that it needs `claude-code-proxy`.
- `scripts/` builds what the tests run and packs `standard.json` into the bundle that gets installed.
- `src/` and `test/` hold the tests. They install the loader into a temporary home and start `cc` with a fake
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

On Windows the test that installs `cc` runs only on GitHub's machines, since it changes the `PATH` of the user.

## Docs

How `spisor-host` installs a loader and starts its tool is described in
[spisor/library's CONTENT.md](https://github.com/spisor/library/blob/main/CONTENT.md), and what the proxy does with a
request in [claude-code-proxy's](https://github.com/forebay/claude-code-proxy/blob/main/CONTENT.md).
