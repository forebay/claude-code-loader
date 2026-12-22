import { execFileSync } from "node:child_process";

/** The whole of the real user's HKCU\\Environment on Windows, where a PATH entry would be written, empty elsewhere. */
export function userEnvironment(): string {
  return process.platform === "win32" ? execFileSync("reg", ["query", "HKCU\\Environment"], { encoding: "utf8" }) : "";
}
