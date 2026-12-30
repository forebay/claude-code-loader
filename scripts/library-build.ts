import { join, resolve } from "node:path";

const IS_WINDOWS = process.platform === "win32";
const EXECUTABLE_ENDING = IS_WINDOWS ? ".exe" : "";

export const REPOSITORY = resolve(import.meta.dirname, "..");
export const SIBLINGS = join(REPOSITORY, "siblings");
export const LIBRARY = join(SIBLINGS, "library");
export const FOREBAY_LIBRARY = join(SIBLINGS, "forebay-library");
export const CONNECTOR_STUB = join(SIBLINGS, "provider-stub");

/** @implNote The library sets its runtime output folder without a configuration's, so MSVC adds `Release` below it. */
export const LIBRARY_BINARIES = IS_WINDOWS ? join(LIBRARY, "build", "bin", "Release") : join(LIBRARY, "build", "bin");
export const FOREBAY_LIBRARY_BINARIES = join(FOREBAY_LIBRARY, "build", "bin");
export const SPISOR_HOST = join(LIBRARY_BINARIES, `spisor-host${EXECUTABLE_ENDING}`);
export const STAGE_BUNDLE = join(LIBRARY_BINARIES, `stage-bundle${EXECUTABLE_ENDING}`);

/** The bundles the library's build stages: `spisor-host`, `runtime`, `c-host` and `typescript-host`. */
export const LIBRARY_BUNDLES = join(LIBRARY_BINARIES, "bundles");

/** The loader's own bundle, which the build stages from standard.json. */
export const LOADER_BUNDLE = join(REPOSITORY, "dist", "host");

/** What the test with the real plugins installs and starts, as the build of the loader's own tests stages it. */
export const TESTED_BUNDLES = join(REPOSITORY, "build", "test", "bundles");

export function sharedLibraryName(target: string): string {
  if (IS_WINDOWS) return `${target}.dll`;
  return process.platform === "darwin" ? `lib${target}.dylib` : `lib${target}.so`;
}
