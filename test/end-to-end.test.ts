import { spawnSync } from "node:child_process";
import { existsSync, mkdirSync, mkdtempSync, readdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { rm } from "node:fs/promises";
import { createServer } from "node:net";
import { tmpdir, userInfo } from "node:os";
import { delimiter, dirname, join } from "node:path";
import { afterAll, beforeAll, describe, expect, it } from "vitest";
import { REPOSITORY, SIBLINGS, TESTED_BUNDLES } from "../scripts/library-build.ts";
import { builtCatalog, checkedSpisorHost, loader, LOADER } from "./catalog-world.js";
import type { World } from "./catalog-world.js";
import { enabledPlugins, pathEntriesOf, setLoaderSetting, setPluginConfig } from "./loader-settings.js";
import { userEnvironment } from "./user-environment.js";

/** @implNote Only GitHub's own machines let a test become root without a password. */
const IS_LINUX_RUNNER = process.platform === "linux" && process.env.GITHUB_ACTIONS === "true" && process.env.RUNNER_ENVIRONMENT === "github-hosted";
const SETTING_TARGET = "setting:";
const CHANGED_PLACEHOLDER_TOKEN = "sk-ant-changed-by-the-user";
const CONNECTOR_STUB_TEXT = "Hello from connector-stub: the provider pipeline works end to end.";
const STUB_CHAIN = [{ provider: "connector-stub", model: "stub-model" }];
/** @implNote connector-stub's model ids name no Claude tier, so no slot derives to it; a user maps them as here. */
const STUB_MODEL_MAP = { opus: STUB_CHAIN, sonnet: STUB_CHAIN, haiku: STUB_CHAIN, fable: STUB_CHAIN };
/** The context window connector-stub gives each of its models. */
const STUB_WINDOW = "200000";
const ASSUMED_WINDOW = "200000";
const STUB_TIERS = ["OPUS", "SONNET", "HAIKU", "FABLE"];
const SESSION_VARIABLES = ["ANTHROPIC_DEFAULT_MODEL", "CLAUDE_CODE_MAX_CONTEXT_TOKENS", "DISABLE_FEEDBACK_COMMAND", "CLAUDE_CODE_DISABLE_FEEDBACK_SURVEY", "DISABLE_ERROR_REPORTING", "DISABLE_TELEMETRY"];
/** What the loader takes for a login of the user's own, by which it hands claude no placeholder. */
const OWN_LOGIN = { ANTHROPIC_API_KEY: "sk-test-own" };
const START = ["open", "--continue"];
/** What the stand-in for Claude Code asks the front door (test/stand_in_claude.c). */
const QUESTION = { path: "/v1/messages", body: { model: "claude-sonnet-4-5", max_tokens: 16, messages: [{ role: "user", content: "hi" }] } };
const LAUNCH_TIMEOUT_MILLISECONDS = 180000;
const SETUP_TIMEOUT_MILLISECONDS = 600000;
/**
 * @implNote On Windows the last session host keeps the base busy as its working directory until its hold interval runs
 * out. The base is removed with the asynchronous `rm`, since node 26's `rmSync` gives up at once whatever its retries.
 */
const REMOVE_RETRIES = 30;
const REMOVE_RETRY_MILLISECONDS = 1000;
const HOST_END_MILLISECONDS = 60000;
const HOST_END_POLL_MILLISECONDS = 250;

/** What the stand-in for Claude Code wrote down: its environment and the proxy's answer to one messages request. */
interface FakeClaudeReport {
  environment: Record<string, string>;
  status: number | null;
  reply: string;
}

/** One command hook of the entry's hooks.json, in the exec form. */
interface CommandHook {
  command: string;
  args: string[];
}

type EntryHooks = Record<"SessionStart", Array<{ matcher?: string; hooks: CommandHook[] }>>;

interface InstallReport {
  /** @implNote A machine with a C compiler has a `cc` already, which an install leaves out and names here. */
  loaders: Array<{ id: string; commands: string[]; refusedCommands: Array<{ name: string }> }>;
}

let world: World;
let catalog: string;
let proxyPort: number;
let environmentBefore: string;
let installed = false;

function systemPath(): string[] {
  const systemRoot = process.env.SystemRoot;
  return systemRoot === undefined ? ["/usr/bin", "/bin"] : [join(systemRoot, "System32"), systemRoot];
}

function signalsUnder(base: string): string {
  const folder = join(base, "signals");
  mkdirSync(folder, { recursive: true });
  writeFileSync(join(folder, "claude.asks"), JSON.stringify(QUESTION));
  return folder;
}

function environmentUnder(base: string): Record<string, string> {
  const user = join(base, "user");
  const systemRoot = process.env.SystemRoot;
  const pathExtensions = process.env.PATHEXT;
  return {
    PATH: [join(TESTED_BUNDLES, "application"), dirname(process.execPath), ...systemPath()].join(delimiter),
    ...(systemRoot === undefined ? {} : { SystemRoot: systemRoot }),
    ...(pathExtensions === undefined ? {} : { PATHEXT: pathExtensions }),
    HOME: user,
    USERPROFILE: user,
    LOCALAPPDATA: join(user, "local"),
    APPDATA: join(user, "roaming"),
    TEMP: join(base, "temp"),
    TMP: join(base, "temp"),
    TMPDIR: join(base, "temp"),
    SPISOR_HOME: join(base, "portable"),
    SPISOR_STATE: join(base, "state"),
    SPISOR_CACHE: join(base, "cache"),
    SPISOR_SECRETS: join(base, "secrets"),
    SPISOR_PATH_ENTRIES: join(base, "path-entries"),
    CLAUDE_CONFIG_DIR: join(user, ".claude"),
    FAKE_APPLICATION_SIGNALS: signalsUnder(base),
  };
}

function freePort(): Promise<number> {
  return new Promise((resolve, reject) => {
    const server = createServer();
    server.once("error", reject);
    server.listen(0, "127.0.0.1", () => {
      const address = server.address();
      server.close(() => (typeof address === "object" && address !== null ? resolve(address.port) : reject(new Error("no port"))));
    });
  });
}

/** The text Claude Code writes before its token, as the loader's standard declares it. */
function authorizationPrefix(): string {
  const standard = JSON.parse(readFileSync(join(REPOSITORY, "standard.json"), "utf8")) as {
    application: { proxy: { placeholder: { authorizationPrefix: string } } };
  };
  return standard.application.proxy.placeholder.authorizationPrefix;
}

interface ProxyManifest {
  frontDoor: { placeholderAuthorization: string };
  config: { defaults: Record<string, unknown> };
}

function proxyManifest(): ProxyManifest {
  return JSON.parse(readFileSync(join(SIBLINGS, "claude-code-proxy", "plugin.json"), "utf8")) as ProxyManifest;
}

/** The key of the setting claude-code-proxy names as the one holding its placeholder authorization. */
function placeholderSetting(): string {
  const target = proxyManifest().frontDoor.placeholderAuthorization;
  expect(target.startsWith(SETTING_TARGET)).toBe(true);
  return target.slice(SETTING_TARGET.length);
}

/** The token claude-code-proxy's default for that setting carries after the standard's prefix. */
function defaultPlaceholderToken(): string {
  const authorization = placeholderSetting()
    .split(".")
    .reduce<unknown>((tree, segment) => (tree as Record<string, unknown>)[segment], proxyManifest().config.defaults);
  expect(typeof authorization).toBe("string");
  expect((authorization as string).startsWith(authorizationPrefix())).toBe(true);
  return (authorization as string).slice(authorizationPrefix().length);
}

/** The run files of the loader's layers: the front door's under its own id, another language's under that and a suffix. */
function recordedRuns(): string[] {
  const runs = join(world.environment.SPISOR_STATE as string, "bundles", "runs");
  if (!existsSync(runs)) return [];
  const layers = readdirSync(runs).filter((identity) => identity === LOADER || identity.startsWith(`${LOADER}.`));
  return layers.flatMap((identity) => readdirSync(join(runs, identity)).filter((name) => name.endsWith(".json")));
}

/**
 * Waits until no run of the loader is recorded, so the next launch starts a session host that reads its settings anew.
 *
 * @implNote A launch while the previous session's host still runs reuses it with what it published at its start, and
 * that host ends at its next prune once the application that held it has exited.
 */
async function sessionHostsEnded(): Promise<void> {
  const deadline = Date.now() + HOST_END_MILLISECONDS;
  while (recordedRuns().length > 0) {
    if (Date.now() > deadline) throw new Error(`a run of ${LOADER} is still recorded: ${recordedRuns().join(", ")}`);
    await new Promise((resolve) => setTimeout(resolve, HOST_END_POLL_MILLISECONDS));
  }
}

/** The hooks of the entry the install wrote for Claude Code. */
function entryHooks(): EntryHooks {
  const file = join(world.environment.SPISOR_STATE as string, "entries", LOADER, "hooks", "hooks.json");
  return (JSON.parse(readFileSync(file, "utf8")) as { hooks: EntryHooks }).hooks;
}

function installedBundles(): string[] {
  const bundles = join(world.environment.SPISOR_CACHE as string, "bundles");
  return existsSync(bundles) ? readdirSync(bundles) : [];
}

/**
 * The command that runs another one where no network is but this computer's own, which takes root to make.
 *
 * @implNote It hands on the world's environment itself: the sudo of newer Ubuntus keeps none, whatever it is asked.
 */
function withoutNetwork(): string[] {
  const { uid, gid } = userInfo();
  const inside = `PATH=/usr/sbin:/usr/bin:/sbin:/bin; ip link set lo up && exec setpriv --reuid=${uid} --regid=${gid} --clear-groups -- env -i "$@"`;
  const variables = Object.entries(world.environment).map(([name, value]) => `${name}=${value}`);
  return ["/usr/bin/sudo", "-n", "/usr/bin/unshare", "--net", "/bin/sh", "-c", inside, "sh", ...variables];
}

/** Starts Claude Code as `cc` does, from the world's environment with `variables` set over it, and reads what it wrote down. */
function launched(variables: Record<string, string> = {}, around: string[] = []): FakeClaudeReport {
  const written = join(world.environment.FAKE_APPLICATION_SIGNALS as string, "claude.json");
  rmSync(written, { force: true });
  const run = loader(world, START, variables, around);
  const output = `${run.stdout}\n${run.stderr}`;
  if (run.status !== 0) throw new Error(`the loader answered ${run.status}: ${output}`);
  if (!existsSync(written)) throw new Error(`Claude Code was not started: ${output}`);
  return JSON.parse(readFileSync(written, "utf8")) as FakeClaudeReport;
}

beforeAll(async () => {
  const base = mkdtempSync(join(tmpdir(), "loader-end-to-end-"));
  world = { base, environment: environmentUnder(base) };
  mkdirSync(world.environment.TEMP as string, { recursive: true });
  mkdirSync(world.environment.SPISOR_PATH_ENTRIES as string, { recursive: true });
  if ((await pathEntriesOf(world)) !== world.environment.SPISOR_PATH_ENTRIES) throw new Error("an install would write the user's own PATH");
  environmentBefore = userEnvironment();
  catalog = await builtCatalog(world);
  proxyPort = await freePort();
}, SETUP_TIMEOUT_MILLISECONDS);

afterAll(async () => {
  try {
    if (installed) checkedSpisorHost(world, ["remove", LOADER]);
    expect(userEnvironment()).toBe(environmentBefore);
  } finally {
    await rm(world.base, { recursive: true, force: true, maxRetries: REMOVE_RETRIES, retryDelay: REMOVE_RETRY_MILLISECONDS });
  }
}, SETUP_TIMEOUT_MILLISECONDS);

describe.sequential("launch claude-code-loader on the TypeScript and the C layer", () => {
  it("installs from the catalog, enabling claude-code-proxy and no other plugin", async () => {
    installed = true;
    const report = JSON.parse(checkedSpisorHost(world, ["install", "--catalog", catalog, "--host", LOADER])) as InstallReport;
    expect(await enabledPlugins(world)).toEqual(["claude-code-proxy"]);
    const { commands, refusedCommands } = report.loaders.find((loader) => loader.id === LOADER)!;
    expect(commands).toEqual(expect.arrayContaining(["ccl", "claude-code-loader"]));
    expect([...commands, ...refusedCommands.map(({ name }) => name)]).toContain("cc");
    expect(installedBundles()).toEqual(expect.arrayContaining(["claude-code-proxy", "typescript-host"]));
    expect(installedBundles()).not.toContain("connector-stub");
    await setPluginConfig(world, "claude-code-proxy", "proxy.port", proxyPort);
    await setPluginConfig(world, "claude-code-proxy", "upstream", `http://127.0.0.1:${await freePort()}`);
  }, LAUNCH_TIMEOUT_MILLISECONDS);

  it("adds none of its variables to a session with no provider and nothing mapped", async () => {
    const { environment } = launched();
    for (const name of SESSION_VARIABLES) expect(environment[name]).toBeUndefined();
    await sessionHostsEnded();
  }, LAUNCH_TIMEOUT_MILLISECONDS);

  it("hands claude the proxy's base URL and the placeholder token, and connector-stub answers through it", async () => {
    checkedSpisorHost(world, ["install", "--catalog", catalog, "--plugin", "connector-stub"]);
    expect(installedBundles()).toContain("c-host");
    await setLoaderSetting(world, "plugins.connector-stub.enabled", true);
    await setPluginConfig(world, "claude-code-proxy", "routing.modelMap", STUB_MODEL_MAP);
    checkedSpisorHost(world, ["action", LOADER, "connector-stub", "login"]);
    const report = launched();
    expect(report.environment.ANTHROPIC_BASE_URL).toMatch(new RegExp(`^http://127\\.0\\.0\\.1:${proxyPort}/[0-9a-f]{64}$`));
    expect(report.environment.ANTHROPIC_AUTH_TOKEN).toBe(defaultPlaceholderToken());
    expect(report.status).toBe(200);
    expect(report.reply).toContain(CONNECTOR_STUB_TEXT);
  }, LAUNCH_TIMEOUT_MILLISECONDS);

  it.runIf(IS_LINUX_RUNNER)("starts and answers where there is no network at all", async () => {
    await sessionHostsEnded();
    const report = launched({}, withoutNetwork());
    expect(report.status).toBe(200);
    expect(report.reply).toContain(CONNECTOR_STUB_TEXT);
    await sessionHostsEnded();
  }, LAUNCH_TIMEOUT_MILLISECONDS);

  it("hands claude each tier's own name, which follows the stored map, and shows the model it holds now", () => {
    const report = launched();
    for (const tier of STUB_TIERS) {
      expect(report.environment[`ANTHROPIC_DEFAULT_${tier}_MODEL`]).toBe(tier.toLowerCase());
      expect(report.environment[`ANTHROPIC_DEFAULT_${tier}_MODEL_NAME`]).toBe("stub-model");
    }
    expect(report.environment.ANTHROPIC_MODEL).toBeUndefined();
  }, LAUNCH_TIMEOUT_MILLISECONDS);

  it("tells claude the smallest window of the mapped models, as the proxy lists it, and to start on the opus tier", () => {
    const { environment } = launched();
    expect(environment.ANTHROPIC_DEFAULT_MODEL).toBe("opus");
    expect(environment.CLAUDE_CODE_MAX_CONTEXT_TOKENS).toBe(STUB_WINDOW);
  }, LAUNCH_TIMEOUT_MILLISECONDS);

  it("switches claude's feedback command and survey off beside a provider, each unless its setting says otherwise", async () => {
    const { environment } = launched();
    expect(environment.DISABLE_FEEDBACK_COMMAND).toBe("1");
    expect(environment.CLAUDE_CODE_DISABLE_FEEDBACK_SURVEY).toBe("1");
    await setLoaderSetting(world, "variables.DISABLE_FEEDBACK_COMMAND", false);
    const switched = launched().environment;
    expect(switched.DISABLE_FEEDBACK_COMMAND).toBeUndefined();
    expect(switched.CLAUDE_CODE_DISABLE_FEEDBACK_SURVEY).toBe("1");
  }, LAUNCH_TIMEOUT_MILLISECONDS);

  it("switches claude's error reports off beside a provider, with a login of the user's own too", async () => {
    expect(launched().environment.DISABLE_ERROR_REPORTING).toBe("1");
    expect(launched(OWN_LOGIN).environment.DISABLE_ERROR_REPORTING).toBe("1");
    await setLoaderSetting(world, "variables.DISABLE_ERROR_REPORTING", false);
    expect(launched().environment).not.toHaveProperty("DISABLE_ERROR_REPORTING");
    await setLoaderSetting(world, "variables.DISABLE_ERROR_REPORTING", true);
  }, LAUNCH_TIMEOUT_MILLISECONDS);

  /** Claude Code takes any value as off, "0" and "false" included, so telemetry is on only while the variable is not there. */
  it("switches claude's telemetry off only where it is handed the placeholder, and either way once the user says so", async () => {
    const without = launched().environment;
    const own = launched(OWN_LOGIN).environment;
    expect([without.ANTHROPIC_AUTH_TOKEN !== undefined, without.DISABLE_TELEMETRY]).toEqual([true, "1"]);
    expect(own).not.toHaveProperty("ANTHROPIC_AUTH_TOKEN");
    expect(own).not.toHaveProperty("DISABLE_TELEMETRY");
    await setLoaderSetting(world, "variables.DISABLE_TELEMETRY", true);
    expect(launched(OWN_LOGIN).environment.DISABLE_TELEMETRY).toBe("1");
    await setLoaderSetting(world, "variables.DISABLE_TELEMETRY", false);
    expect(launched().environment).not.toHaveProperty("DISABLE_TELEMETRY");
  }, LAUNCH_TIMEOUT_MILLISECONDS);

  it("leaves every one of those variables the user set as the user set it", () => {
    const own = { ANTHROPIC_DEFAULT_MODEL: "sonnet", CLAUDE_CODE_MAX_CONTEXT_TOKENS: "64000", CLAUDE_CODE_DISABLE_FEEDBACK_SURVEY: "0" };
    expect(launched(own).environment).toMatchObject(own);
  }, LAUNCH_TIMEOUT_MILLISECONDS);

  it("assumes a window for a mapped model no provider lists, and has claude's own start hook tell the user", async () => {
    const unlisted = [{ provider: "connector-stub", model: "unlisted-model" }];
    await setPluginConfig(world, "claude-code-proxy", "routing.modelMap", { opus: unlisted });
    const { environment } = launched();
    await setPluginConfig(world, "claude-code-proxy", "routing.modelMap", STUB_MODEL_MAP);
    expect(environment.CLAUDE_CODE_MAX_CONTEXT_TOKENS).toBe(ASSUMED_WINDOW);
    const told = entryHooks().SessionStart.find(({ matcher }) => matcher === "startup|resume|fork")!.hooks[0]!;
    const run = spawnSync(told.command, told.args, { cwd: world.base, env: environment, encoding: "utf8", timeout: LAUNCH_TIMEOUT_MILLISECONDS });
    expect(Object.keys(JSON.parse(run.stdout))).toEqual(["systemMessage"]);
    expect(JSON.parse(run.stdout).systemMessage).toContain("no provider has listed connector-stub:unlisted-model so far");
  }, LAUNCH_TIMEOUT_MILLISECONDS);

  it("shows claude the model the proxy answers a tier with that the user mapped nothing to", async () => {
    await setPluginConfig(world, "claude-code-proxy", "routing.modelMap", { haiku: [{ provider: "connector-stub", model: "stub-fast" }] });
    await sessionHostsEnded();
    const { environment } = launched();
    for (const tier of STUB_TIERS) {
      expect(environment[`ANTHROPIC_DEFAULT_${tier}_MODEL`]).toBe(tier.toLowerCase());
      expect(environment[`ANTHROPIC_DEFAULT_${tier}_MODEL_NAME`]).toBe("stub-fast");
    }
    await setPluginConfig(world, "claude-code-proxy", "routing.modelMap", STUB_MODEL_MAP);
    await sessionHostsEnded();
  }, LAUNCH_TIMEOUT_MILLISECONDS);

  it("leaves claude its own names for its models while none is chosen, whose prompt its own login then answers", async () => {
    await setPluginConfig(world, "claude-code-proxy", "routing.modelMap", {});
    await sessionHostsEnded();
    const { environment, reply } = launched(OWN_LOGIN);
    for (const tier of STUB_TIERS) expect(environment[`ANTHROPIC_DEFAULT_${tier}_MODEL`]).toBeUndefined();
    for (const name of ["ANTHROPIC_DEFAULT_MODEL", "ANTHROPIC_MODEL", "CLAUDE_CODE_MAX_CONTEXT_TOKENS"]) expect(environment[name]).toBeUndefined();
    expect(environment.DISABLE_ERROR_REPORTING).toBe("1");
    expect(reply).not.toContain(CONNECTOR_STUB_TEXT);
    expect(launched().reply).toContain("no model is chosen, and this window was opened without your Claude login");
    await setPluginConfig(world, "claude-code-proxy", "routing.modelMap", STUB_MODEL_MAP);
    await sessionHostsEnded();
  }, LAUNCH_TIMEOUT_MILLISECONDS);

  it("takes nothing a launch around it set for the user's own", () => {
    const outside = launched({ CLAUDE_CODE_MAX_CONTEXT_TOKENS: "64000" }).environment;
    expect(launched(outside).environment.CLAUDE_CODE_MAX_CONTEXT_TOKENS).toBe("64000");
    expect(launched({ ...outside, CLAUDE_CODE_MAX_CONTEXT_TOKENS: STUB_WINDOW }).environment.CLAUDE_CODE_MAX_OUTPUT_TOKENS).toBeUndefined();
  }, LAUNCH_TIMEOUT_MILLISECONDS);

  it("shortens claude's replies for a small window, here the user's own, and not for a large one", () => {
    expect(launched().environment.CLAUDE_CODE_MAX_OUTPUT_TOKENS).toBeUndefined();
    expect(launched({ CLAUDE_CODE_MAX_CONTEXT_TOKENS: "64000" }).environment.CLAUDE_CODE_MAX_OUTPUT_TOKENS).toBe("16000");
  }, LAUNCH_TIMEOUT_MILLISECONDS);

  it("hands claude no placeholder when claude has a login of its own, keeping the proxy's base URL", () => {
    const withKey = launched({ ANTHROPIC_API_KEY: "sk-ant-own-key" });
    expect(withKey.environment.ANTHROPIC_BASE_URL).toMatch(new RegExp(`^http://127\\.0\\.0\\.1:${proxyPort}/[0-9a-f]{64}$`));
    expect(withKey.environment.ANTHROPIC_AUTH_TOKEN).toBeUndefined();
    const tokenFile = join(world.environment.CLAUDE_CONFIG_DIR as string, ".credentials.json");
    writeFileSync(tokenFile, JSON.stringify({ claudeAiOauth: { accessToken: "own", refreshToken: "own", scopes: ["user:inference"] } }));
    try {
      expect(launched().environment.ANTHROPIC_AUTH_TOKEN).toBeUndefined();
    } finally {
      rmSync(tokenFile);
    }
    const ownToken = launched({ ANTHROPIC_AUTH_TOKEN: "sk-ant-own-token" });
    expect(ownToken.environment.ANTHROPIC_AUTH_TOKEN).toBe("sk-ant-own-token");
  }, LAUNCH_TIMEOUT_MILLISECONDS);

  it("takes an account whose tokens claude emptied for none, but on a Mac, whose keychain claude asks first", () => {
    const directory = world.environment.CLAUDE_CONFIG_DIR as string;
    const files = { ".claude.json": { oauthAccount: { accountUuid: "own" } }, ".credentials.json": { claudeAiOauth: { accessToken: "", refreshToken: "", expiresAt: 0 } } };
    for (const [name, content] of Object.entries(files)) writeFileSync(join(directory, name), JSON.stringify(content));
    try {
      expect(launched().environment.ANTHROPIC_AUTH_TOKEN === undefined).toBe(process.platform === "darwin");
    } finally {
      for (const name of Object.keys(files)) rmSync(join(directory, name));
    }
  }, LAUNCH_TIMEOUT_MILLISECONDS);

  it("hands claude the placeholder the user set on claude-code-proxy, the one setting the proxy drops", async () => {
    await setPluginConfig(world, "claude-code-proxy", placeholderSetting(), `${authorizationPrefix()}${CHANGED_PLACEHOLDER_TOKEN}`);
    await sessionHostsEnded();
    const report = launched();
    expect(report.environment.ANTHROPIC_AUTH_TOKEN).toBe(CHANGED_PLACEHOLDER_TOKEN);
    expect(report.status).toBe(200);
  }, LAUNCH_TIMEOUT_MILLISECONDS);

  it("refuses naming the setting once claude-code-proxy is disabled", async () => {
    await setLoaderSetting(world, "plugins.claude-code-proxy.enabled", false);
    const run = loader(world, START);
    expect(run.status).not.toBe(0);
    expect(`${run.stdout}${run.stderr}`).toContain("plugins.claude-code-proxy.enabled");
  }, LAUNCH_TIMEOUT_MILLISECONDS);
});
