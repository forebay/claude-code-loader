# Claude Launcher - Specifications & Test Requirements

## Goal
The loader standard that runs Claude Code on spisor-host, declared as data in `standard.json` and staged into the
loader's bundle by the library's `stage-bundle loader`.

## Requirements
- [ ] **Parity**: Core functionality must mirror the opencode-loader exactly.
- [ ] **Command**: `spisor-host install` places the `cc` command, which launches Claude Code with the environment the loader's session host publishes.
- [ ] **Required proxy plugin**: The standard requires `claude-code-proxy`, the front door the session host serves on `127.0.0.1:<proxy.port>`; a launch whose required plugin is missing or disabled is refused with the fix that restores it.
- [ ] **Account login**: A provider's accounts are added with `spisor-host action claude-code-loader <provider> login`, and a login made while Claude Code runs takes effect without a restart.
- [ ] **No Default Provider**: Must NOT have a preinstalled default provider.
- [ ] **Empty State**: With no provider running, requests pass through to Anthropic on the user's own login. With providers running but none offering a model for a request, the request is answered 503 naming each provider's login action and `routing.modelMap` in the loader's settings file, and never passed through.
- [ ] **Context window**: With a model mapped, Claude Code is started with `ANTHROPIC_DEFAULT_MODEL=opus` and, once a provider serves the session, `CLAUDE_CODE_MAX_CONTEXT_TOKENS` set to the smallest window of all mapped models, fallbacks included, as the proxy's `/v1/models` lists them. A model whose provider states no window counts with 200000, never with Claude Code's 1M, and the launch names it, with that number and where to state the real one. A model no provider has listed yet counts with the size it had at an earlier start, else with 200000, and the launch says which. Claude Code assumes 1M tokens for a model it does not know, and ignores the second variable for the `[1m]` form it starts with unless the first is set.
- [ ] **Tiers nobody mapped**: Claude Code keeps the sizes of its own models for `opus`, `sonnet`, `haiku` and `fable`, whatever answers them. So with a provider, each of them the model map leaves out is handed the model `claude-code-proxy` says it would answer it with, a GET of `/v1/models/<tier>`; a tier a `claude-` model or nothing answers is left to Claude Code. A full id of Claude's own given with `--model` keeps Claude Code's own size.
- [ ] **What the launch says is seen**: Claude Code draws over what was written before it started, so its `SessionStart` hook, on `startup` and `resume`, prints the same lines as `systemMessage`, which it shows to the user and never sends to the model.
- [ ] **Small models**: Claude Code keeps room for a reply of 32000 tokens free, so with a smallest window under 100000 it is also started with `CLAUDE_CODE_MAX_OUTPUT_TOKENS`: a quarter of the window, or the model's own output limit when that is lower. Under 45000 tokens Claude Code, whose own first request takes about 13500, compacts at nearly every turn even so, and the launch names that model on stderr. The numbers are measured with Claude Code 2.1.355 and stand in `standard.json`.
- [ ] **What leaves past the proxy**: In a session with a provider, `/feedback`, `/bug`, `/share` and the feedback survey, which send the conversation to Anthropic, are off. The loader's settings `variables.DISABLE_FEEDBACK_COMMAND` and `variables.CLAUDE_CODE_DISABLE_FEEDBACK_SURVEY` switch each: `true` keeps it off, `false` leaves it as Claude Code has it. What holds for a user who set neither is `sessionVariables.default` in `standard.json`.
- [ ] **The user's own values win**: A variable set in the environment is never replaced by one of these, an empty one included, and Claude Code itself puts the `env` of its `settings.json` above both. A session with no provider and nothing mapped is started with exactly the user's environment beside the proxy's address and placeholder.
- [ ] **The window from inside Claude Code**: `/spisor:ui` opens spisor's window through `spisor-host ui claude-code-loader --window`, run by the entry's `UserPromptExpansion` hook with `--refused-exit 2`. A refusal (a headless install, a missing boot hint, a start that fails) exits 2, which blocks the prompt and shows the refusal and its fix to the user. A start exits 0 and the command's neutral text then reaches the model: an exit 0 blocks only by printing a JSON `decision: block`, which spisor-host does not print.

## Why the entry is shaped as it is
- The entry is a directory marketplace whose one plugin runs the boot stub on `SessionStart` and on `/spisor:ui`.
- Only `extraKnownMarketplaces.spisor` and `enabledPlugins["spisor@spisor"]` are written into the settings, never
  `hooks`: a settings member is set wholesale, so setting `hooks.SessionStart` would replace the user's own hooks.
- Every hook uses the exec form, with `args`, so no path is ever quoted for a shell.
