The loader standard that runs Claude Code on spisor-host. It is data, `standard.json`: the application, its `cc` command,
the entry in Claude Code's settings and the plugin it requires, `claude-code-proxy`.

## Usage

`cc` starts Claude Code with the arguments you give it. A provider you installed gets an account with
`spisor-host action claude-code-loader <provider> login`. With no provider, Claude Code runs as it does on its own.
