import { join } from "node:path";
import { describedLibrary } from "@weivel/typescript/testing";
import type { BoundDefinition } from "@weivel/typescript/host";
import { LIBRARY_BUNDLES } from "../scripts/library-build.ts";
import type { World } from "./catalog-world.js";

export const LOADER = "claude-code-loader";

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

/** Writes a setting of the loader's own into its application layer, as a user editing its settings file would. */
export function setLoaderSetting(world: World, key: string, value: unknown): Promise<void> {
  return withLoaderHome(world, (described, home) =>
    described.get("settings")!.set!({ scope: { home, portable: world.environment.SPISOR_HOME }, change: { key, value, layer: APPLICATION_LAYER } }),
  );
}

/** Writes one configuration value of `plugin` into the loader's application layer, as its `ctx.config.set` would. */
export function setPluginConfig(world: World, plugin: string, key: string, value: unknown): Promise<void> {
  return withLoaderHome(world, (described, home) =>
    described.get("config")!.set!({
      plugin: { home, portable: world.environment.SPISOR_HOME, plugin, config: {}, settings: [] },
      change: { key, value, layer: APPLICATION_LAYER },
    }),
  );
}
