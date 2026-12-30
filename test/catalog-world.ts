import { execFileSync, spawnSync } from "node:child_process";
import type { SpawnSyncReturns } from "node:child_process";
import { copyFileSync, cpSync, mkdirSync, mkdtempSync, readdirSync, readFileSync, rmSync } from "node:fs";
import { dirname, join } from "node:path";
import { bundlePlugin } from "@weivel/typescript/bundle";
import {
  CONNECTOR_STUB,
  FOREBAY_LIBRARY,
  FOREBAY_LIBRARY_BINARIES,
  LIBRARY_BUNDLES,
  SIBLINGS,
  SPISOR_HOST,
  STAGE_BUNDLE,
  TESTED_BUNDLES,
  sharedLibraryName,
} from "../scripts/library-build.ts";

const RUN_TIMEOUT_MILLISECONDS = 120000;

export const LOADER = "claude-code-loader";
export const PLUGINS = ["claude-code-proxy", "connector-stub"];

/** Where a plugin is checked out when its repository goes by another name than it does. */
const CHECKOUTS: Readonly<Record<string, string>> = { "connector-stub": CONNECTOR_STUB };

/** A temp machine: its base directory and the environment every process of the test runs with. */
export interface World {
  base: string;
  environment: Record<string, string>;
}

/** A plugin.json as far as its staging reads it: a plugin in TypeScript names the source its entry is bundled from. */
interface PluginManifest {
  entry: string;
  bundle?: { entry: string };
}

function platformKey(): string {
  return execFileSync(STAGE_BUNDLE, ["platform"], { encoding: "utf8" }).trim();
}

/** forebay-library as a catalog folder: its declaration, its binary and its contract schemas. */
function stagedForebayLibrary(stage: string): string {
  const directory = join(stage, "forebay-library");
  mkdirSync(directory, { recursive: true });
  copyFileSync(join(FOREBAY_LIBRARY, "library.json"), join(directory, "library.json"));
  copyFileSync(join(FOREBAY_LIBRARY_BINARIES, sharedLibraryName("forebay_library")), join(directory, sharedLibraryName("forebay_library")));
  cpSync(join(FOREBAY_LIBRARY, "contracts"), join(directory, "contracts"), { recursive: true });
  return directory;
}

/** The built entry of the plugin checked out at `source`: bundled into `scratch`, or as its own CMake build left it. */
function builtEntry(source: string, manifest: PluginManifest, scratch: string): string | Promise<string> {
  if (manifest.bundle === undefined) return join(source, "build", "bin", manifest.entry);
  return bundlePlugin(join(source, manifest.bundle.entry), scratch);
}

/** The plugin's checkout as a catalog folder: its plugin.json and what it built at the entry it names. */
async function stagedPlugin(stage: string, plugin: string): Promise<string> {
  const source = CHECKOUTS[plugin] ?? join(SIBLINGS, plugin);
  const manifest = JSON.parse(readFileSync(join(source, "plugin.json"), "utf8")) as PluginManifest;
  const directory = join(stage, plugin);
  const scratch = mkdtempSync(join(stage, `${plugin}-bundle-`));
  try {
    const entry = await builtEntry(source, manifest, scratch);
    mkdirSync(dirname(join(directory, manifest.entry)), { recursive: true });
    copyFileSync(entry, join(directory, manifest.entry));
    copyFileSync(join(source, "plugin.json"), join(directory, "plugin.json"));
  } finally {
    rmSync(scratch, { recursive: true, force: true });
  }
  return directory;
}

/** Where an install puts the program of the loader, which the commands of the user start. */
function installedLoader(world: World): string {
  const versions = join(world.environment.SPISOR_CACHE as string, "bundles", LOADER);
  const [version] = readdirSync(versions);
  return join(versions, version as string, platformKey(), process.platform === "win32" ? `${LOADER}.exe` : LOADER);
}

/** Runs the installed loader with `words` in the world's environment, `variables` set over it, answering the whole run; `around` is a command to run it in. */
export function loader(world: World, words: string[], variables: Record<string, string> = {}, around: string[] = []): SpawnSyncReturns<string> {
  const env = { ...world.environment, ...variables };
  const [program, ...rest] = [...around, installedLoader(world), ...words];
  return spawnSync(program as string, rest, { cwd: world.base, env, encoding: "utf8", timeout: RUN_TIMEOUT_MILLISECONDS });
}

function checked(run: SpawnSyncReturns<string>, what: string): string {
  if (run.status === 0) return run.stdout;
  throw new Error(`${what} answered ${run.status}: ${run.stdout}\n${run.stderr}${run.error === undefined ? "" : `\n${run.error.message}`}`);
}

/** Runs spisor-host with `arguments_` in the world's environment, answering the whole run. */
export function spisorHost(world: World, arguments_: string[]): SpawnSyncReturns<string> {
  return spawnSync(SPISOR_HOST, arguments_, { cwd: world.base, env: world.environment, encoding: "utf8", timeout: RUN_TIMEOUT_MILLISECONDS });
}

/** Runs spisor-host, refusing anything but a success. */
export function checkedSpisorHost(world: World, arguments_: string[]): string {
  return checked(spisorHost(world, arguments_), `spisor-host ${arguments_.join(" ")}`);
}

/**
 * Builds a local catalog of the library's spisor-host, runtime, c-host and typescript-host bundles, forebay-library,
 * the terminal library, this loader and the plugins it is tested with, answering its index.
 */
export async function builtCatalog(world: World): Promise<string> {
  const stage = join(world.base, "stage");
  mkdirSync(stage, { recursive: true });
  const platform = platformKey();
  const plugins: string[] = [];
  for (const plugin of PLUGINS) plugins.push(await stagedPlugin(stage, plugin));
  const catalog = join(world.base, "catalog");
  checkedSpisorHost(world, [
    "catalog",
    "build",
    ...plugins.flatMap((plugin) => ["--plugin", plugin]),
    ...["spisor-host", "c-host", "typescript-host"].flatMap((host) => ["--host", `${join(LIBRARY_BUNDLES, host)}@${platform}`]),
    "--host",
    `${join(TESTED_BUNDLES, LOADER)}@${platform}`,
    "--library",
    `runtime=${join(LIBRARY_BUNDLES, "runtime")}@${platform}`,
    "--library",
    `forebay-library=${stagedForebayLibrary(stage)}@${platform}`,
    "--library",
    `terminal-pages=${join(TESTED_BUNDLES, "terminal-pages")}@${platform}`,
    "--out",
    catalog,
  ]);
  return join(catalog, "catalog.json");
}
