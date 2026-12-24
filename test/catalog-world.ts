import { execFileSync, spawnSync } from "node:child_process";
import type { SpawnSyncReturns } from "node:child_process";
import { copyFileSync, cpSync, mkdirSync, mkdtempSync, readFileSync, rmSync } from "node:fs";
import { dirname, join } from "node:path";
import { bundlePlugin } from "@weivel/typescript/bundle";
import {
  CONNECTOR_STUB,
  FOREBAY_LIBRARY,
  FOREBAY_LIBRARY_BINARIES,
  LIBRARY_BUNDLES,
  LOADER_BUNDLE,
  SIBLINGS,
  SPISOR_HOST,
  STAGE_BUNDLE,
  sharedLibraryName,
} from "../scripts/library-build.ts";

const RUN_TIMEOUT_MILLISECONDS = 120000;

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
 * this loader's bundle and the plugins it is tested with, answering its index.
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
    LOADER_BUNDLE,
    "--library",
    `runtime=${join(LIBRARY_BUNDLES, "runtime")}@${platform}`,
    "--library",
    `forebay-library=${stagedForebayLibrary(stage)}@${platform}`,
    "--out",
    catalog,
  ]);
  return join(catalog, "catalog.json");
}
