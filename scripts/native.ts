import { execFileSync } from "node:child_process";
import { existsSync } from "node:fs";
import { join } from "node:path";
import { FOREBAY_LIBRARY, LIBRARY, CONNECTOR_STUB, REPOSITORY, SIBLINGS } from "./library-build.ts";

/** The library's targets the tests run: the host, the stager and the spisor-host, runtime, c-host and typescript-host bundles. */
const LIBRARY_TARGETS = ["spisor_host", "stage_bundle", "spisor_host_bundles", "typescript_host_bundle"];

function cmake(cmakeArguments: readonly string[]): void {
  execFileSync("cmake", cmakeArguments, { stdio: "inherit" });
}

function requireCheckout(source: string): void {
  if (!existsSync(join(source, "CMakeLists.txt"))) throw new Error(`${source} is missing: check out what repo.json pins there`);
}

/**
 * Builds `targets` of the checkout at `source` in Release under its `build` folder.
 *
 * @implNote typescript-host is bundled from the loader's own weivel/typescript checkout, the commit the library pins.
 */
function built(source: string, targets: readonly string[], configure: readonly string[] = []): void {
  requireCheckout(source);
  const build = join(source, "build");
  cmake(["-S", source, "-B", build, "-DCMAKE_BUILD_TYPE=Release", ...configure]);
  cmake(["--build", build, "--config", "Release", "--target", ...targets]);
}

/** Fails unless the install carries one commit of every repository: one library, one forebay-library, one weivel. */
function requireOneCommitOfEach(): void {
  requireCheckout(LIBRARY);
  cmake([`-DREPO=${REPOSITORY}`, "-P", join(LIBRARY, "cmake", "check_install_pins.cmake")]);
}

requireOneCommitOfEach();
built(LIBRARY, LIBRARY_TARGETS, [`-DSPISOR_WEIVEL_TYPESCRIPT_DIR=${join(SIBLINGS, "typescript")}`]);
built(FOREBAY_LIBRARY, ["forebay_library"]);
built(CONNECTOR_STUB, ["connector_stub"]);
built(REPOSITORY, ["loader_bundles"]);
