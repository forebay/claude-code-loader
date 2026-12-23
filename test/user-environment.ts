import { execFileSync } from "node:child_process";
import { mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

const USER_ENVIRONMENT_KEY = "HKCU\\Environment";
const EXPORT_HEADER = "Windows Registry Editor Version 5.00";
const FULL_KEY = "HKEY_CURRENT_USER\\Environment";
const BYTE_ORDER_MARK = "\ufeff";
const REGISTRY_TYPES = { REG_SZ: 1, REG_EXPAND_SZ: 2 } as const;

/** The user's Path as the registry holds it: its type and every character of it, the closing NUL among them. */
export interface PathValue {
  type: number;
  stored: string;
}

/** The whole of the real user's HKCU\\Environment on Windows, where a PATH entry would be written, empty elsewhere. */
export function userEnvironment(): string {
  return process.platform === "win32" ? execFileSync("reg", ["query", USER_ENVIRONMENT_KEY], { encoding: "utf8" }) : "";
}

export function pathValue(type: keyof typeof REGISTRY_TYPES, text: string): PathValue {
  return { type: REGISTRY_TYPES[type], stored: `${text}\0` };
}

/** Calls `use` with the path of a .reg file that is gone afterwards. */
function withRegistryFile<Answer>(use: (file: string) => Answer): Answer {
  const folder = mkdtempSync(join(tmpdir(), "user-environment-"));
  try {
    return use(join(folder, "environment.reg"));
  } finally {
    rmSync(folder, { recursive: true, force: true });
  }
}

/**
 * The lines of HKCU\\Environment as `reg export` writes them, a value on one line each.
 *
 * @implNote `reg query` prints in the console's code page, which loses characters; an export is UTF-16 and spells a
 * REG_EXPAND_SZ byte by byte.
 */
function exportedLines(): string[] {
  const exported = withRegistryFile((file) => {
    execFileSync("reg", ["export", USER_ENVIRONMENT_KEY, file, "/y"], { stdio: "pipe" });
    return readFileSync(file, "utf16le");
  });
  return exported.replaceAll(/\\\r\n\s+/g, "").split("\r\n");
}

const isPathLine = (line: string): boolean => /^"path"=/i.test(line);

function readValue(written: string): PathValue {
  if (written.startsWith("\"")) return pathValue("REG_SZ", written.slice(1, -1).replaceAll(/\\(.)/g, "$1"));
  const [, type, bytes] = /^hex\((\d+)\):(.*)$/.exec(written) ?? [];
  if (type === undefined || bytes === undefined) throw new Error(`the user's Path is of a kind this cannot read: ${written.slice(0, 80)}`);
  return { type: Number(type), stored: Buffer.from(bytes.replaceAll(",", ""), "hex").toString("utf16le") };
}

/** The user's own Path in the registry, or undefined for none. */
export function userPath(): PathValue | undefined {
  const line = exportedLines().find(isPathLine);
  return line === undefined ? undefined : readValue(line.slice(line.indexOf("=") + 1));
}

/** Everything else HKCU\\Environment holds. */
export function userEnvironmentBesidePath(): string[] {
  return exportedLines().filter((line) => !isPathLine(line));
}

function writtenValue(value: PathValue | undefined): string {
  if (value === undefined) return "-";
  const bytes = Buffer.from(value.stored, "utf16le").toString("hex").match(/../g) ?? [];
  return `hex(${value.type}):${bytes.join(",")}`;
}

/** Writes the user's own Path, or takes it away for undefined. Only for a machine that is thrown away afterwards. */
export function setUserPath(value: PathValue | undefined): void {
  const lines = [EXPORT_HEADER, "", `[${FULL_KEY}]`, `"Path"=${writtenValue(value)}`, "", ""];
  withRegistryFile((file) => {
    writeFileSync(file, `${BYTE_ORDER_MARK}${lines.join("\r\n")}`, "utf16le");
    execFileSync("reg", ["import", file], { stdio: "pipe" });
  });
}
