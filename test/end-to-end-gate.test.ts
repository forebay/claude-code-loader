import { describe, expect, it } from "vitest";
import { runsEndToEnd } from "./end-to-end-gate.js";

const RUNNER = { GITHUB_ACTIONS: "true", RUNNER_TEMP: "D:\\a\\_temp" };

describe("the end-to-end test's gate", () => {
  it("runs on Linux and macOS whatever the environment says", () => {
    expect(runsEndToEnd({ platform: "linux", environment: {}, temporaryRoot: "/tmp" })).toBe(true);
    expect(runsEndToEnd({ platform: "darwin", environment: {}, temporaryRoot: "/var/folders/x" })).toBe(true);
  });

  it("runs on Windows only on a GitHub Actions runner whose temp base lies in RUNNER_TEMP", () => {
    expect(runsEndToEnd({ platform: "win32", environment: RUNNER, temporaryRoot: "D:\\a\\_temp" })).toBe(true);
    expect(runsEndToEnd({ platform: "win32", environment: RUNNER, temporaryRoot: "d:\\A\\_temp\\nested" })).toBe(true);
  });

  it("does not run on a Windows machine that only says CI", () => {
    expect(runsEndToEnd({ platform: "win32", environment: { CI: "true" }, temporaryRoot: "C:\\Users\\someone\\AppData\\Local\\Temp" })).toBe(false);
  });

  it("does not run on Windows when the temp base lies outside RUNNER_TEMP or RUNNER_TEMP is unset", () => {
    expect(runsEndToEnd({ platform: "win32", environment: RUNNER, temporaryRoot: "C:\\Users\\someone\\AppData\\Local\\Temp" })).toBe(false);
    expect(runsEndToEnd({ platform: "win32", environment: RUNNER, temporaryRoot: "D:\\a\\_temp2" })).toBe(false);
    expect(runsEndToEnd({ platform: "win32", environment: { GITHUB_ACTIONS: "true" }, temporaryRoot: "D:\\a\\_temp" })).toBe(false);
    expect(runsEndToEnd({ platform: "win32", environment: { RUNNER_TEMP: "D:\\a\\_temp" }, temporaryRoot: "D:\\a\\_temp" })).toBe(false);
  });
});
