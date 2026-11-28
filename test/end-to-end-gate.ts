import { win32 } from "node:path";

/** Where the end-to-end test would run: the system, the environment and the folder its temp base is made in. */
export interface GateFacts {
  platform: NodeJS.Platform;
  environment: Readonly<Record<string, string | undefined>>;
  temporaryRoot: string;
}

function liesUnderOnWindows(path: string, root: string): boolean {
  const between = win32.relative(root.toLowerCase(), path.toLowerCase());
  return between === "" || (!between.startsWith("..") && !win32.isAbsolute(between));
}

/**
 * Whether the end-to-end test runs: everywhere but on Windows, where only on a GitHub Actions runner whose temp base
 * lies in the runner's own temporary folder.
 *
 * @implNote The install requests the `cc` command, which on Windows writes the real user PATH (RULES section 8), so
 * there it runs only where that PATH belongs to a disposable runner.
 */
export function runsEndToEnd(facts: GateFacts): boolean {
  if (facts.platform !== "win32") return true;
  const runnerTemporary = facts.environment.RUNNER_TEMP;
  if (facts.environment.GITHUB_ACTIONS !== "true" || runnerTemporary === undefined || runnerTemporary === "") return false;
  return liesUnderOnWindows(facts.temporaryRoot, runnerTemporary);
}
