import { readFileSync } from "node:fs";
import { join } from "node:path";
import { describedLibrary } from "@weivel/typescript/testing";
import type { BoundDefinition } from "@weivel/typescript/host";
import { LIBRARY_BUNDLES, SIBLINGS } from "../scripts/library-build.ts";
import { LOADER } from "./catalog-world.js";
import type { World } from "./catalog-world.js";

const APPLICATION_LAYER = 1;

/** Calls `use` with runtime's services and the loader's registered home, then unloads runtime. */
async function withLoaderHome(world: World, use: (described: ReadonlyMap<string, BoundDefinition>, home: string) => Promise<unknown>): Promise<void> {
  const runtime = describedLibrary(join(LIBRARY_BUNDLES, "runtime"));
  try {
    const registered = (await runtime.described.get("registry")!.get!({ argument: { state: world.environment.SPISOR_STATE, id: LOADER } })) as {
      registration?: { home?: string };
    };
    const home = registered.registration?.home;
    if (typeof home !== "string") throw new Error(`${LOADER} is not registered`);
    await use(runtime.described, home);
  } finally {
    await runtime.close();
  }
}

/** The folder that stands in for the user's own PATH in every run of `world`, as runtime resolves it, or null for none. */
export async function pathEntriesOf(world: World): Promise<string | null> {
  const runtime = describedLibrary(join(LIBRARY_BUNDLES, "runtime"));
  try {
    const answer = (await runtime.described.get("places")!.resolve!({ argument: { environment: Object.entries(world.environment).map(([name, value]) => ({ name, value })) } })) as {
      path_entries?: string | null;
    };
    return answer.path_entries ?? null;
  } finally {
    await runtime.close();
  }
}

/** Writes a setting of the loader's own into its application layer, as a user editing its settings file would. */
export function setLoaderSetting(world: World, key: string, value: unknown): Promise<void> {
  return withLoaderHome(world, (described, home) =>
    described.get("settings")!.set!({ scope: { home, portable: world.environment.SPISOR_HOME }, change: { key, value, layer: APPLICATION_LAYER } }),
  );
}

/** The plugins the loader's settings switch on. */
export async function enabledPlugins(world: World): Promise<string[]> {
  let enabled: string[] = [];
  await withLoaderHome(world, async (described, home) => {
    const settings = (await described.get("settings")!.all!({ scope: { home, portable: world.environment.SPISOR_HOME } })) as { plugins?: Record<string, { enabled?: boolean }> };
    enabled = Object.entries(settings.plugins ?? {}).filter(([, plugin]) => plugin.enabled === true).map(([id]) => id);
  });
  return enabled;
}

interface Manifest {
  access?: unknown;
  settings?: Record<string, { type?: string; remembered?: boolean }>;
}

/** What a set reads of the manifest of `plugin`, a sibling: which settings the access store holds, and which are remembered. */
function manifestOf(plugin: string): { access: unknown; settings: unknown[] } {
  const { access = [], settings = {} } = JSON.parse(readFileSync(join(SIBLINGS, plugin, "plugin.json"), "utf8")) as Manifest;
  const remembered = Object.entries(settings).filter(([, declaration]) => declaration.remembered === true);
  return { access, settings: remembered.map(([key, { type }]) => ({ key, type, layer: 0, remembered: 1 })) };
}

/** Writes one setting of `plugin` into the loader's application layer, as the user's set through the host would. */
export function setPluginConfig(world: World, plugin: string, key: string, value: unknown): Promise<void> {
  return withLoaderHome(world, (described, home) =>
    described.get("config")!.set!({
      plugin: { home, portable: world.environment.SPISOR_HOME, plugin, config: {}, ...manifestOf(plugin) },
      change: { key, value, layer: APPLICATION_LAYER },
    }),
  );
}
