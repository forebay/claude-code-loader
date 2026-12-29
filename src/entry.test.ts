import { existsSync, mkdtempSync, readdirSync, readFileSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { describedLibrary } from "@weivel/typescript/testing";
import { afterEach, beforeEach, describe, expect, it } from "vitest";
import { LIBRARY_BUNDLES, REPOSITORY } from "../scripts/library-build.ts";

const LOADER_ID = "sample-loader";
const PLACE_NAMES = ["state", "cache", "home"] as const;
const STANDARD = JSON.parse(readFileSync(join(REPOSITORY, "standard.json"), "utf8")) as { application: Record<string, unknown> };

/** The entry of version 1.14.0, the last with the command /spisor:ui and the hook that ran it. */
const ENTRY_WITH_THE_COMMAND = JSON.parse(readFileSync(join(import.meta.dirname, "__fixtures__", "entry.1.14.0.json"), "utf8")) as object;

/** One group of the entry's hooks.json: what Claude Code runs for a session start whose cause the matcher names. */
interface StartHooks {
  matcher?: string;
  hooks: Array<{ args: string[] }>;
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
    await runtime.described.get("hosts.2")!.register_host!({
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

/** The events the written entry answers when Claude Code starts a session for `cause`; a group without a matcher answers all. */
function eventsOn(cause: string): string[] {
  const file = join(places.state, "entries", LOADER_ID, "hooks", "hooks.json");
  const groups = (JSON.parse(readFileSync(file, "utf8")) as { hooks: { SessionStart: StartHooks[] } }).hooks.SessionStart;
  return groups.filter(({ matcher }) => matcher === undefined || matcher.split("|").includes(cause)).flatMap(({ hooks }) => hooks.map(({ args }) => args[3]!));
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

  it.each([
    ["startup", ["session-start", "told-at-launch"]],
    ["resume", ["session-start", "told-at-launch"]],
    ["fork", ["session-start", "told-at-launch"]],
    ["clear", ["session-start"]],
    ["compact", []],
  ])("answers a session start for %s with %j, so a compaction, which keeps its session, starts nothing", async (cause, events) => {
    await writtenEntry();
    expect(eventsOn(cause)).toEqual(events);
  });

  it("has neither the command /spisor:ui nor its hook after an update over a version that had them", async () => {
    const root = join(places.state, "entries", LOADER_ID);
    const hooks = (): string[] => Object.keys((JSON.parse(readFileSync(join(root, "hooks", "hooks.json"), "utf8")) as { hooks: object }).hooks);
    await writtenEntry({ ...STANDARD.application, entry: ENTRY_WITH_THE_COMMAND });
    expect(existsSync(join(root, "commands", "ui.md"))).toBe(true);
    expect(hooks()).toContain("UserPromptExpansion");
    await writtenEntry();
    expect(existsSync(join(root, "commands"))).toBe(false);
    expect(hooks()).toEqual(["SessionStart"]);
  });
});
