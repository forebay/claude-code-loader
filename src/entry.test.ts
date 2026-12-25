import { existsSync, mkdtempSync, readdirSync, readFileSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { describedLibrary } from "@weivel/typescript/testing";
import { afterEach, beforeEach, describe, expect, it } from "vitest";
import { LIBRARY_BUNDLES, REPOSITORY } from "../scripts/library-build.ts";

const LOADER_ID = "sample-loader";
const HOOKS_FILE = "{{entryRoot}}/hooks/hooks.json";
const PLACE_NAMES = ["state", "cache", "home"] as const;
const STANDARD = JSON.parse(readFileSync(join(REPOSITORY, "standard.json"), "utf8")) as { application: Record<string, unknown> };

interface EntryFile {
  path: string;
  json?: { hooks?: Record<string, unknown> };
  text?: string;
}

/** The application as version 1.14.0 declared it, with the command /spisor:ui and the hook that ran it. */
function applicationWithTheCommand(): Record<string, unknown> {
  const application = structuredClone(STANDARD.application) as { entry: { directories: string[]; files: EntryFile[] } };
  application.entry.directories.push("{{entryRoot}}/commands");
  application.entry.files.push({ path: "{{entryRoot}}/commands/ui.md", text: "Open it\n" });
  application.entry.files.find(({ path }) => path === HOOKS_FILE)!.json!.hooks!.UserPromptExpansion = [
    { matcher: "spisor:ui", hooks: [{ type: "command", command: "{{boot}}", args: ["{{bootedHost}}", "ui"], timeout: 30 }] },
  ];
  return application as unknown as Record<string, unknown>;
}

type Places = Record<(typeof PLACE_NAMES)[number], string>;

let base: string;
let places: Places;

beforeEach(() => {
  base = mkdtempSync(join(tmpdir(), "loader-entry-"));
  places = { state: join(base, "state"), cache: join(base, "cache"), home: join(base, "home") };
});

afterEach(() => {
  rmSync(base, { recursive: true, force: true });
});

async function writtenEntry(application: Record<string, unknown> = STANDARD.application): Promise<void> {
  const runtime = describedLibrary(join(LIBRARY_BUNDLES, "runtime"));
  try {
    await runtime.described.get("hosts")!.register_host!({
      argument: {
        state: places.state,
        registration: {
          id: LOADER_ID,
          version: "1.0.0",
          home: places.home,
          application: { id: application.id },
          provenance: { method: "catalog", version: "1.0.0", location: places.cache, os: "linux", architecture: "x64", installed_at: "2026-11-09T00:00:00.000Z" },
          requires_command: 0,
        },
        commands: [],
        environment: [
          { name: "PATH", value: join(base, "path") },
          { name: "HOME", value: join(base, "user") },
          { name: "USERPROFILE", value: join(base, "user") },
        ],
      },
    });
    const install = runtime.described.get("install")!;
    const answer = (await install.entry!({
      argument: { state: places.state, cache: places.cache, loader: LOADER_ID, home: places.home, application, language: null },
    })) as { written: number };
    expect(answer.written).toBe(1);
  } finally {
    await runtime.close();
  }
}

function escapedForJson(path: string): string {
  return JSON.stringify(path).slice(1, -1);
}

/** Names a temporary place by its token and writes the rest of the path alike on every OS. */
function portable(text: string): string {
  let result = text;
  for (const name of PLACE_NAMES) {
    result = result.split(escapedForJson(places[name])).join(`<${name}>`).split(places[name]).join(`<${name}>`);
  }
  return result.replace(/<(?:state|cache|home)>(?:\\\\|\\|\/|[\w.-])*/g, (path) => path.replace(/(?:\\\\|\\)/g, "/").replace(/\.exe$/, ""));
}

function treeOf(root: string, prefix: string, tree: Record<string, string | null>): void {
  for (const entry of readdirSync(root, { withFileTypes: true }).sort((left, right) => left.name.localeCompare(right.name))) {
    const relative = `${prefix}/${entry.name}`;
    if (entry.isDirectory()) {
      tree[relative] = null;
      treeOf(join(root, entry.name), relative, tree);
    } else {
      tree[relative] = portable(readFileSync(join(root, entry.name), "utf8"));
    }
  }
}

describe("the entry the loader writes", () => {
  it("is exactly these files", async () => {
    await writtenEntry();
    const tree: Record<string, string | null> = {};
    if (existsSync(join(places.state, "entries"))) treeOf(join(places.state, "entries"), "<state>/entries", tree);
    treeOf(places.home, "<home>", tree);
    await expect(JSON.stringify(tree, null, 2)).toMatchFileSnapshot("__snapshots__/entry.written.json");
  });

  it("has neither the command /spisor:ui nor its hook after an update over a version that had them", async () => {
    const root = join(places.state, "entries", LOADER_ID);
    const hooks = (): string[] => Object.keys((JSON.parse(readFileSync(join(root, "hooks", "hooks.json"), "utf8")) as { hooks: object }).hooks);
    await writtenEntry(applicationWithTheCommand());
    expect(existsSync(join(root, "commands", "ui.md"))).toBe(true);
    expect(hooks()).toContain("UserPromptExpansion");
    await writtenEntry();
    expect(existsSync(join(root, "commands"))).toBe(false);
    expect(hooks()).toEqual(["SessionStart"]);
  });
});
