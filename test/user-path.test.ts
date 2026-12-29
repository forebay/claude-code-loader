import { execFileSync } from "node:child_process";
import { copyFileSync, mkdirSync, mkdtempSync, readdirSync, readFileSync, realpathSync, renameSync, writeFileSync } from "node:fs";
import { rm } from "node:fs/promises";
import { userInfo } from "node:os";
import { delimiter, dirname, join } from "node:path";
import { describedLibrary } from "@weivel/typescript/testing";
import { afterAll, afterEach, beforeAll, describe, expect, it } from "vitest";
import { LIBRARY_BUNDLES, TESTED_BUNDLES } from "../scripts/library-build.ts";
import { builtCatalog, checkedSpisorHost, LOADER } from "./catalog-world.js";
import type { World } from "./catalog-world.js";
import { isDisposableWindowsRunner } from "./disposable-runner.js";
import { setPluginConfig } from "./loader-settings.js";
import { inNewCmd, inNewPowerShell, newEnvironment } from "./new-terminal.js";
import { pathValue, setUserPath, userEnvironmentBesidePath, userPath } from "./user-environment.js";
import type { PathValue } from "./user-environment.js";

const IS_DISPOSABLE = isDisposableWindowsRunner({ platform: process.platform, environment: process.env, user: userInfo().username });
const SETUP_TIMEOUT_MILLISECONDS = 600000;
const TEST_TIMEOUT_MILLISECONDS = 300000;
const SET_ASIDE = ".set-aside";
const TAKEN = ".before-spisor";
/** More than the 2047 characters the Windows dialog and `setx` once cut a Path at. */
const LONG_PATH = Array.from({ length: 90 }, (_, index) => `C:\\long path ${index}\\with some words\\bin`).join(";");
const NO_UPSTREAM = "http://127.0.0.1:9";
const PLUGIN = "user-path-test";
const ONE_ENTRY_CHARACTERS = 40;
const SEVERAL_ENTRIES_CHARACTERS = 6000;

interface LoaderReport {
  id: string;
  commands: string[];
  refusedCommands: Array<{ name: string }>;
}

/** What the stand-in for Claude Code prints for its version (test/stand_in_claude.c). */
const STAND_IN_VERSION = "stand-in (Claude Code)";

describe.runIf(IS_DISPOSABLE)("an install on the user's own PATH and credentials", () => {
  let base: string;
  let catalog: string;
  let application: string;
  let state: string;
  let ours: string;
  let originalPath: PathValue | undefined;
  let setAside: string[] = [];
  let isInstalled = false;

  /** The machine as a terminal opened now sees it, with Claude Code and this Node on its PATH. */
  async function machine(): Promise<World> {
    const environment = await newEnvironment();
    const name = Object.keys(environment).find((candidate) => candidate.toLowerCase() === "path")!;
    environment[name] = [application, dirname(process.execPath), environment[name]].join(delimiter);
    return { base, environment };
  }

  async function installed(...options: string[]): Promise<LoaderReport> {
    isInstalled = true;
    const printed = checkedSpisorHost(await machine(), ["install", "--catalog", catalog, "--host", LOADER, ...options]);
    return (JSON.parse(printed) as { loaders: LoaderReport[] }).loaders.find(({ id }) => id === LOADER)!;
  }

  async function removed(): Promise<void> {
    checkedSpisorHost(await machine(), ["remove", LOADER]);
    isInstalled = false;
  }

  /** The files `cc` starts in a new cmd, the first of them the one that runs. */
  async function ccInCmd(): Promise<string[]> {
    return (await inNewCmd("where cc 2>nul")).split("\r\n").filter((line) => line !== "");
  }

  async function ccInPowerShell(): Promise<string> {
    return (await inNewPowerShell("(Get-Command cc -ErrorAction SilentlyContinue).Source")).trim();
  }

  /** The Path an install leaves: `before` with our folder as its last entry, of the type it had. */
  function withOurs(before: PathValue | undefined): PathValue {
    if (before === undefined) return pathValue("REG_EXPAND_SZ", ours);
    const text = before.stored.slice(0, -1);
    const separator = text === "" || text.endsWith(";") ? "" : ";";
    return { type: before.type, stored: `${text}${separator}${ours}\0` };
  }

  beforeAll(async () => {
    originalPath = userPath();
    base = realpathSync(mkdtempSync(join(process.env.RUNNER_TEMP!, "user-path-")));
    application = join(base, "application");
    mkdirSync(application);
    copyFileSync(join(TESTED_BUNDLES, "application", "claude.exe"), join(application, "claude.exe"));
    const environment = await newEnvironment();
    state = join(environment.LOCALAPPDATA!, "spisor");
    ours = join(state, "bin");
    setAside = await ccInCmd();
    for (const file of setAside) renameSync(file, `${file}${SET_ASIDE}`);
    catalog = await builtCatalog(await machine());
  }, SETUP_TIMEOUT_MILLISECONDS);

  afterEach(async () => {
    if (isInstalled) await removed();
  }, TEST_TIMEOUT_MILLISECONDS);

  afterAll(async () => {
    setUserPath(originalPath);
    for (const file of setAside) renameSync(`${file}${SET_ASIDE}`, file);
    await rm(base, { recursive: true, force: true, maxRetries: 30, retryDelay: 1000 });
  }, SETUP_TIMEOUT_MILLISECONDS);

  it.each([
    ["is missing", undefined],
    ["is empty", pathValue("REG_EXPAND_SZ", "")],
    ["is a REG_SZ", pathValue("REG_SZ", "C:\\one;C:\\two words\\bin")],
    ["is a REG_EXPAND_SZ naming a variable", pathValue("REG_EXPAND_SZ", "%USERPROFILE%\\bin;C:\\two;%UNSET_VARIABLE%\\x")],
    ["is longer than 2047 characters", pathValue("REG_EXPAND_SZ", `%USERPROFILE%\\bin;${LONG_PATH}`)],
    ["ends with a semicolon", pathValue("REG_EXPAND_SZ", "C:\\one;C:\\two;")],
    ["holds empty entries and one twice", pathValue("REG_SZ", ";C:\\one;;C:\\one;;")],
    ["holds umlauts and characters of no western code page", pathValue("REG_SZ", "C:\\Jörg Müßig\\bin;C:\\Žižkov\\Жук\\日本")],
  ])("adds its one entry to a Path that %s, and leaves it as it was", async (_kind, before) => {
    setUserPath(before);
    expect(userPath()).toEqual(before);
    const beside = userEnvironmentBesidePath();

    expect((await installed()).commands).toContain("cc");

    expect(userPath()).toEqual(withOurs(before));
    expect((await ccInCmd())[0]).toBe(join(ours, "cc.exe"));
    expect(await ccInPowerShell()).toBe(join(ours, "cc.exe"));

    await removed();

    expect(userPath()).toEqual(before);
    expect(userEnvironmentBesidePath()).toEqual(beside);
    expect(await ccInCmd()).toEqual([]);
    expect(await ccInPowerShell()).toBe("");
  }, TEST_TIMEOUT_MILLISECONDS);

  it.each([
    ["as it writes it", (folder: string) => folder],
    ["in other letters and with a backslash at its end", (folder: string) => `${folder.toUpperCase()}\\`],
  ])("leaves a Path alone that already holds its entry, %s", async (_spelling, spelled) => {
    const before = pathValue("REG_EXPAND_SZ", `C:\\one;${spelled(ours)};%USERPROFILE%\\two`);
    setUserPath(before);

    await installed();

    expect(userPath()).toEqual(before);
    expect((await ccInCmd())[0]?.toLowerCase()).toBe(join(ours, "cc.exe").toLowerCase());

    await removed();

    expect(userPath()).toEqual(before);
  }, TEST_TIMEOUT_MILLISECONDS);

  it("takes only its own entry away from a Path the user added to since", async () => {
    setUserPath(pathValue("REG_EXPAND_SZ", "%USERPROFILE%\\bin"));
    await installed();
    setUserPath(pathValue("REG_EXPAND_SZ", `%USERPROFILE%\\bin;${ours};C:\\since`));

    await removed();

    expect(userPath()).toEqual(pathValue("REG_EXPAND_SZ", "%USERPROFILE%\\bin;C:\\since"));
  }, TEST_TIMEOUT_MILLISECONDS);

  it("starts Claude Code with cc in a new terminal", async () => {
    setUserPath(pathValue("REG_EXPAND_SZ", `${application};${dirname(process.execPath)}`));
    await installed();
    const places = { SPISOR_STATE: state, SPISOR_HOME: join((await newEnvironment()).USERPROFILE!, ".spisor") };
    await setPluginConfig({ base, environment: places }, "claude-code-proxy", "upstream", NO_UPSTREAM);

    expect((await inNewCmd("cc --version")).trim()).toBe(STAND_IN_VERSION);
    expect((await inNewPowerShell("cc --version")).trim()).toBe(STAND_IN_VERSION);
  }, TEST_TIMEOUT_MILLISECONDS);

  it("leaves another program's cc alone until --take-command, and gives it back on removal", async () => {
    const foreign = join(base, "foreign");
    const files = { cc: "#!/bin/sh\necho foreign\n", "cc.cmd": "@echo foreign\r\n", "cc.ps1": "'foreign'\r\n" };
    mkdirSync(foreign);
    for (const [name, content] of Object.entries(files)) writeFileSync(join(foreign, name), content);
    const contents = (): Record<string, string> =>
      Object.fromEntries(readdirSync(foreign).sort().map((name) => [name, readFileSync(join(foreign, name), "utf8")]));
    const before = pathValue("REG_EXPAND_SZ", `${foreign};%USERPROFILE%\\bin`);
    setUserPath(before);

    const left = await installed();

    expect(left.refusedCommands.map(({ name }) => name)).toEqual(["cc"]);
    expect(contents()).toEqual(files);
    expect((await inNewCmd("cc")).trim()).toBe("foreign");

    const taken = await installed("--take-command", "cc");

    expect(taken.commands).toContain("cc");
    expect(contents()).toEqual(Object.fromEntries(Object.entries(files).map(([name, content]) => [`${name}${TAKEN}`, content])));
    expect(userPath()).toEqual(withOurs(before));
    expect(await ccInCmd()).toEqual([join(ours, "cc.exe")]);
    expect(await ccInPowerShell()).toBe(join(ours, "cc.exe"));

    await removed();

    expect(contents()).toEqual(files);
    expect(userPath()).toEqual(before);
    expect((await inNewCmd("cc")).trim()).toBe("foreign");
    expect((await inNewPowerShell("cc")).trim()).toBe("foreign");
  }, TEST_TIMEOUT_MILLISECONDS);

  it.each([
    ["one entry", ONE_ENTRY_CHARACTERS],
    ["several entries", SEVERAL_ENTRIES_CHARACTERS],
  ])("leaves nothing in the Credential Manager of a key that took %s there, once it is removed", async (_size, characters) => {
    const targets = (): string[] => execFileSync("cmdkey", ["/list"], { encoding: "latin1" }).split("\r\n").filter((line) => line.includes("target="));
    const environment = Object.entries(await newEnvironment()).map(([name, value]) => ({ name, value }));
    const before = targets();
    const runtime = describedLibrary(join(LIBRARY_BUNDLES, "runtime"));
    try {
      const places = (await runtime.described.get("places")!.resolve!({ argument: { environment } })) as { secrets_file: string; force_file_store: number };
      expect(places.force_file_store).toBe(0);
      const entry = { places: { secrets_file: places.secrets_file, force_file_store: 0 }, plugin: PLUGIN, name: "key" };
      const secrets = runtime.described.get("secrets")!;

      await secrets.set!({ argument: { ...entry, value: "k".repeat(characters) } });
      expect(targets().filter((line) => line.includes(PLUGIN)).length).toBeGreaterThan(characters === ONE_ENTRY_CHARACTERS ? 0 : 1);
      await secrets.remove!({ argument: entry });

      expect(targets()).toEqual(before);
    } finally {
      await runtime.close();
    }
  }, TEST_TIMEOUT_MILLISECONDS);
});
