import { execFileSync } from "node:child_process";
import { existsSync, mkdtempSync, readFileSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

const START_PROCESS = "exit (Invoke-CimMethod Win32_Process Create -Arguments @{CommandLine=$env:NEW_TERMINAL}).ReturnValue";
const RUN_BOUND_MILLISECONDS = 120000;
const POLL_MILLISECONDS = 100;

/**
 * What `command` prints in a cmd opened anew, with the environment Windows gives the user's programs from now on.
 *
 * @implNote A child of this process would inherit its environment. Windows Management starts a process for the user with
 * the variables the registry holds at that moment, as Explorer does after a change.
 */
export async function inNewCmd(command: string, encoding: BufferEncoding = "latin1"): Promise<string> {
  const folder = mkdtempSync(join(tmpdir(), "new-terminal-"));
  const printed = join(folder, "printed");
  const ended = join(folder, "ended");
  try {
    const line = `cmd.exe /d /s /c "(${command}) > "${printed}" 2>&1 & echo ended> "${ended}""`;
    execFileSync("powershell", ["-NoProfile", "-NonInteractive", "-Command", START_PROCESS], { env: { ...process.env, NEW_TERMINAL: line }, stdio: "pipe" });
    const deadline = Date.now() + RUN_BOUND_MILLISECONDS;
    while (!existsSync(ended)) {
      if (Date.now() > deadline) throw new Error(`a new cmd did not end: ${command}\n${readFileSync(printed, encoding)}`);
      await new Promise((resolve) => setTimeout(resolve, POLL_MILLISECONDS));
    }
    return readFileSync(printed, encoding);
  } finally {
    rmSync(folder, { recursive: true, force: true, maxRetries: 10, retryDelay: 100 });
  }
}

/** What `command` prints in a PowerShell opened anew. It may hold no double quote. */
export function inNewPowerShell(command: string): Promise<string> {
  return inNewCmd(`powershell -NoProfile -NonInteractive -Command "${command}"`);
}

/**
 * The variables a terminal opened now starts with.
 *
 * @implNote They are printed by a cmd with /u, whose own commands write UTF-16, so no code page loses a character.
 */
export async function newEnvironment(): Promise<Record<string, string>> {
  const lines = (await inNewCmd("cmd /d /u /c set", "utf16le")).split("\r\n").filter((line) => line.lastIndexOf("=") > 0);
  return Object.fromEntries(lines.map((line) => [line.slice(0, line.indexOf("=", 1)), line.slice(line.indexOf("=", 1) + 1)]));
}
